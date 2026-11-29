#include <Arduino.h>

// Phase 1 wiring + line-following test (no FreeRTOS yet).
// Board: ESP32 DevKit V1 (classic ESP32, 30-pin). Same pins in Wokwi and on the robot.
// Wokwi: LEDs stand in for the L298N IN pins (brightness = PWM), slide switches for the IR sensors.
//
// Step 1 (setup): self-test lights every motor pin in turn, so you can check the wiring.
// Step 2 (loop):  simple line following from the 3 IR sensors, with an obstacle stop.

// ---------- Pins (from the brief) ----------
// Motors: {IN forward, IN reverse}. If a real wheel spins backwards, swap its two pins here.
const uint8_t FR[2] = {12, 13};  // A: front-right
const uint8_t FL[2] = {27, 26};  // B: front-left
const uint8_t RR[2] = {2, 4};    // C: rear-right
const uint8_t RL[2] = {16, 17};  // D: rear-left

// IR sensors, left -> right. 39 and 36 are input-only with no internal pull-ups.
const uint8_t IR_PINS[3] = {18, 39, 36};
// Level a sensor outputs over the tape. KY-033 is usually HIGH on black; confirm on the real module.
const int LINE_LEVEL = HIGH;

const uint8_t TRIG = 33;
const uint8_t ECHO = 35;  // real robot: needs a 5 V -> 3.3 V divider
const long OBSTACLE_CM = 20;

// ---------- Tuning ----------
// Track design: outer sensors ~28 mm from centre on 19 mm tape, so a straight line only
// reads 010, 100 or 001. 011/110 = real branch or corner, 111 = room/station mark,
// 000 = line between two sensors (keep the last steering) until LOST_MS passes.
const int BASE_SPEED = 150;      // 0..255
const int STEER = 100;           // speed difference when correcting drift
const unsigned long LOST_MS = 300;  // 000 longer than this = line lost (FR-18)
const int EVENT_CONFIRM = 2;     // same event pattern on N reads in a row before acting

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins.
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM. (8 PWM channels of the 16 available.)
void setMotor(const uint8_t m[2], int speed) {
  speed = constrain(speed, -255, 255);
  if (speed >= 0) {
    analogWrite(m[1], 0);
    analogWrite(m[0], speed);
  } else {
    analogWrite(m[0], 0);
    analogWrite(m[1], -speed);
  }
}

void drive(int left, int right) {
  setMotor(FL, left);
  setMotor(RL, left);
  setMotor(FR, right);
  setMotor(RR, right);
}

// ---------- Ultrasonic ----------
long readDistanceCm() {
  digitalWrite(TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG, LOW);
  unsigned long us = pulseIn(ECHO, HIGH, 6000);  // 6 ms timeout ~ 1 m range
  if (us == 0) return 999;                       // no echo: treat as clear
  return us / 58;
}

// ---------- Self-test ----------
void selfTest() {
  const uint8_t *motors[4] = {FR, FL, RR, RL};
  const char *names[4] = {"A FR", "B FL", "C RR", "D RL"};
  for (int i = 0; i < 4; i++) {
    Serial.printf("%s forward (pin %d)\r\n", names[i], motors[i][0]);
    setMotor(motors[i], 255);
    delay(700);
    Serial.printf("%s reverse (pin %d)\r\n", names[i], motors[i][1]);
    setMotor(motors[i], -255);
    delay(700);
    setMotor(motors[i], 0);
  }
  Serial.println("Ramp test: all forward 0 -> 255");
  for (int s = 0; s <= 255; s += 15) {
    drive(s, s);
    delay(60);
  }
  drive(0, 0);
  Serial.println("Self-test done. Line following starts.\r\n");
}

void setup() {
  Serial.begin(115200);
  for (int i = 0; i < 3; i++) pinMode(IR_PINS[i], INPUT);
  pinMode(TRIG, OUTPUT);
  pinMode(ECHO, INPUT);
  drive(0, 0);
  Serial.println("Phase 1 wiring test (ESP32 DevKit V1)");
  selfTest();
}

uint8_t readPattern() {
  // Bits: L C R  (e.g. 0b011 = centre + right over tape)
  uint8_t p = 0;
  for (int i = 0; i < 3; i++) {
    p = (p << 1) | (digitalRead(IR_PINS[i]) == LINE_LEVEL ? 1 : 0);
  }
  return p;
}

void loop() {
  static int lastSteer = 0;           // -1 = steering left, 0 = straight, +1 = steering right
  static unsigned long zeroSince = 0; // when 000 started (0 = not in 000)
  static uint8_t lastP = 0xFF;
  static int sameCount = 0;

  uint8_t p = readPattern();
  char pattern[4] = {char('0' + ((p >> 2) & 1)), char('0' + ((p >> 1) & 1)), char('0' + (p & 1)), '\0'};

  // Debounce: count how many reads in a row gave the same pattern.
  sameCount = (p == lastP) ? sameCount + 1 : 1;
  lastP = p;
  bool confirmed = sameCount >= EVENT_CONFIRM;

  if (p != 0b000) zeroSince = 0;

  long cm = readDistanceCm();
  const char *state;
  int left = 0;
  int right = 0;

  if (cm < OBSTACLE_CM) {
    state = "OBSTACLE";  // stop
  } else {
    switch (p) {
      case 0b010:  // centred
        lastSteer = 0;
        state = "STRAIGHT";
        break;
      case 0b100:  // drifted right, line under left sensor -> steer left
        lastSteer = -1;
        state = "STEER_LEFT";
        break;
      case 0b001:  // drifted left, line under right sensor -> steer right
        lastSteer = +1;
        state = "STEER_RIGHT";
        break;
      case 0b000:  // line between sensors: keep last steering until timeout
        if (zeroSince == 0) zeroSince = millis();
        if (millis() - zeroSince > LOST_MS) {
          lastSteer = 0;
          state = "LINE_LOST";  // stop and report (FR-18)
        } else {
          state = "GAP";
        }
        break;
      case 0b011:
        state = confirmed ? "BRANCH_RIGHT" : "STRAIGHT";  // right branch or corner
        break;
      case 0b110:
        state = confirmed ? "BRANCH_LEFT" : "STRAIGHT";   // left branch
        break;
      case 0b111:
        state = confirmed ? "MARK" : "STRAIGHT";          // room or station mark
        break;
      default:  // 101: not possible on this track
        state = "INVALID";
        break;
    }
  }

  // Motors. Events stop the robot for now; real firmware sends them to Delivery,
  // which answers with turn left / turn right / straight / stop from the route table.
  bool moving = !strcmp(state, "STRAIGHT") || !strcmp(state, "STEER_LEFT") ||
                !strcmp(state, "STEER_RIGHT") || !strcmp(state, "GAP");
  if (moving) {
    left = BASE_SPEED + STEER * lastSteer;   // steer left -> left side slower
    right = BASE_SPEED - STEER * lastSteer;
  }
  drive(left, right);

  static unsigned long lastPrint = 0;
  if (millis() - lastPrint >= 200) {
    lastPrint = millis();
    Serial.printf("ir=%s dist=%ldcm state=%s L=%d R=%d\r\n", pattern, cm, state, left, right);
  }
  delay(20);
}