#include <Arduino.h>

// Phase 1 wiring test for the ESP32-S3 DevKit: runs in Wokwi and on the real robot with the same pins.
// In Wokwi, LEDs stand in for the L298N inputs (brightness = PWM speed)
// and slide switches stand in for the 5 IR line sensors.

// Motor pins: {IN forward, IN reverse}. If a real wheel spins backwards, swap its two pins here.
const uint8_t FL[2] = {4, 5};
const uint8_t RL[2] = {6, 7};
const uint8_t FR[2] = {15, 16};
const uint8_t RR[2] = {17, 18};

// IR sensors, S1 (far left) to S5 (far right).
const uint8_t IR_PINS[5] = {10, 11, 12, 13, 14};
// Level a sensor outputs when it is over the tape. Check your module: many output LOW on black.
const int LINE_LEVEL = HIGH;

const uint8_t TRIG = 21;
const uint8_t ECHO = 47;  // on real hardware this pin needs a 5 V -> 3.3 V divider
const long OBSTACLE_CM = 20;

const int BASE_SPEED = 150;  // 0..255
const float KP = 40.0;       // steering gain; tune on the real robot

// One PWM channel per motor (the ESP32-S3 has only 8 LEDC channels; the servo needs one too).
// Forward: IN1 = PWM, IN2 = LOW. Reverse: IN2 = HIGH, IN1 = inverted PWM
// (L298N: IN1 LOW + IN2 HIGH drives backwards, both HIGH brakes).
void setMotor(const uint8_t m[2], int speed) {
  speed = constrain(speed, -255, 255);
  if (speed >= 0) {
    digitalWrite(m[1], LOW);
    analogWrite(m[0], speed);
  } else {
    digitalWrite(m[1], HIGH);
    analogWrite(m[0], 255 + speed);  // e.g. speed -200 -> PWM 55 -> 200/255 reverse
  }
}

void drive(int left, int right) {
  setMotor(FL, left);
  setMotor(RL, left);
  setMotor(FR, right);
  setMotor(RR, right);
}

long readDistanceCm() {
  digitalWrite(TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG, LOW);
  unsigned long us = pulseIn(ECHO, HIGH, 30000);
  if (us == 0) return 999;  // no echo: treat as clear
  return us / 58;
}

void setup() {
  Serial.begin(115200);
  for (int i = 0; i < 5; i++) pinMode(IR_PINS[i], INPUT);
  const uint8_t *motors[4] = {FL, RL, FR, RR};
  for (int i = 0; i < 4; i++) pinMode(motors[i][1], OUTPUT);  // direction pins
  pinMode(TRIG, OUTPUT);
  pinMode(ECHO, INPUT);
  drive(0, 0);
  Serial.println("Phase 1 wiring test");
}

void loop() {
  // Read the line: pattern string for telemetry, weighted error for steering.
  char pattern[6];
  int active = 0;
  int sum = 0;
  for (int i = 0; i < 5; i++) {
    bool onLine = digitalRead(IR_PINS[i]) == LINE_LEVEL;
    pattern[i] = onLine ? '1' : '0';
    if (onLine) {
      active++;
      sum += i - 2;  // weights: -2 -1 0 +1 +2
    }
  }
  pattern[5] = '\0';

  long cm = readDistanceCm();
  const char *state;
  int left = 0;
  int right = 0;

  if (cm < OBSTACLE_CM) {
    state = "OBSTACLE";        // stop
  } else if (active == 0) {
    state = "LINE_LOST";       // stop
  } else if (active >= 4) {
    state = "JUNCTION";        // stop for now; real firmware looks up the route table
  } else {
    float error = (float)sum / active;  // negative = line is to the left
    int correction = (int)(KP * error);
    left = BASE_SPEED + correction;
    right = BASE_SPEED - correction;
    state = "FOLLOW";
  }

  drive(left, right);

  static unsigned long lastPrint = 0;
  if (millis() - lastPrint >= 200) {
    lastPrint = millis();
    Serial.printf("ir=%s dist=%ldcm state=%s L=%d R=%d\n", pattern, cm, state, left, right);
  }
  delay(20);
}
