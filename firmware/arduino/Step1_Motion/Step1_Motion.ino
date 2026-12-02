// =====================================================================
// Step1_Motion.ino: Arduino IDE version of firmware/src/main.cpp (Step 1: Motion alone)
// ---------------------------------------------------------------------
// Generated from commit 18972b8: firmware/src/main.cpp + lib/Motors, lib/LineSensor,
// lib/Events and lib/Motion, pasted into one file in that order. Same pins, timing,
// priorities and logic. Do not edit here: change the PlatformIO files and regenerate.
//
// Arduino IDE setup:
//   - Boards Manager: "esp32 by Espressif Systems" 3.3.x (brief: core 3.3.12).
//   - Tools > Board: "DOIT ESP32 DEVKIT V1". Serial Monitor: 115200 baud.
//   - If upload fails with the L298Ns wired: GPIO 12 must be LOW at boot and GPIO 2
//     LOW while uploading (both are motor pins). Upload with the wheels off the ground.
//
// What to expect (wheels off the ground, sensors over the tape):
//   010 -> all wheels forward, same speed.  100 -> left side slower.  001 -> right side slower.
//   000 -> keeps the last steering, then stops after LOST_MS and prints event=LINE_LOST once.
//   011 / 110 / 111 held -> stops and prints event=BRANCH_RIGHT / BRANCH_LEFT / MARK once.
//   A wheel turning backwards on "forward" -> swap its two pins in the Motors section.
// =====================================================================
#include <Arduino.h>

// #####################################################################
// Motors
// #####################################################################
// ---------- Pins ----------
// Motors: {IN forward, IN reverse}.
struct Motor {
  uint8_t fwd;
  uint8_t rev;
};

extern const Motor FR;  // A: front-right
extern const Motor FL;  // B: front-left
extern const Motor RR;  // C: rear-right
extern const Motor RL;  // D: rear-left

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
// speed -255..255: positive = forward, negative = reverse, 0 = stop.
void setMotor(Motor m, int speed);

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right);
// ---------- Pins ----------
// Motors: {IN forward, IN reverse}.
const Motor FR = {27, 26};  // A: front-right
const Motor FL = {12, 13};  // B: front-left
const Motor RR = {2, 4};    // C: rear-right
const Motor RL = {16, 17};  // D: rear-left

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
void setMotor(Motor m, int speed) {
  speed = constrain(speed, -255, 255); // bounds the input incase we have a bad value like 300 or −400
  if (speed >= 0) {
    analogWrite(m.rev, 0);
    analogWrite(m.fwd, speed);
  } else {
    analogWrite(m.fwd, 0);
    analogWrite(m.rev, -speed);
  }
}

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right) {
  setMotor(FL, left);
  setMotor(RL, left);
  setMotor(FR, right);
  setMotor(RR, right);
}

// #####################################################################
// LineSensor
// #####################################################################
// IR sensors, left -> right. 39 and 36 are input-only, no pull-ups.
// Polled from the Motion task only: no interrupts on 36/39 (they glitch while Wi-Fi is active).
const uint8_t IR_PINS[3] = {34, 39, 36};

// Level a sensor outputs over the tape. KY-033 is usually HIGH on black; confirm on the real module.
const int LINE_LEVEL = HIGH;

// ---------- Geometry ----------
// Tape 20.3 mm, sensors 20.1 mm apart centre-to-centre, 17 mm above the floor.
//    Spacing is slightly less than the tape, so drifting can briefly read 011/110:
//     events must be confirmed on EVENT_CONFIRM consecutive reads before acting.

void lineSensorBegin() {
  pinMode(IR_PINS[0], INPUT);
  pinMode(IR_PINS[1], INPUT);
  pinMode(IR_PINS[2], INPUT);
}

// ---------- IR ----------
// Returns bits L C R, e.g. 0b011 = centre + right over the tape.
uint8_t readPattern() {
  uint8_t p = 0;
  for (int i = 0; i < 3; i++) {
    p = (p << 1) | (digitalRead(IR_PINS[i]) == LINE_LEVEL ? 1 : 0);
  }
  return p;
}

// #####################################################################
// Events
// #####################################################################
// ---------- Events Motion reports (to Delivery from step 4 on; printed for now) ----------
enum LineEvent : uint8_t { // : uint8_t makes each event 1 byte
  EV_NONE = 0,
  EV_BRANCH_RIGHT = 1,  // 011: right branch or right-hand corner
  EV_BRANCH_LEFT = 2,   // 110: left branch
  EV_MARK = 3,          // 111: room / station mark (or a T met from its stem on the way back)
  EV_LINE_LOST = 4,     // 000 for longer than LOST_MS
};

// Event name for Serial prints.
const char *eventName(LineEvent e);
const char *eventName(LineEvent e) { // Keep it for now, for debugging
  switch (e) {
    case EV_BRANCH_RIGHT: return "BRANCH_RIGHT";
    case EV_BRANCH_LEFT:  return "BRANCH_LEFT";
    case EV_MARK:         return "MARK";
    case EV_LINE_LOST:    return "LINE_LOST";
    default:              return "NONE";
  }
}

// #####################################################################
// Motion
// #####################################################################
// ---------- Tuning ----------
const int32_t BASE_SPEED = 150;                  // 0..255 PWM; NFR-03 target is 0.2 m/s
const int32_t STEER = 50;                        // speed difference when correcting drift
const uint32_t LOST_MS = 300;                    // 000 longer than this = line lost (FR-18)
const uint8_t EVENT_CONFIRM = 2;                 // same event pattern on N reads in a row

// ---------- Task configuration ----------
// Priorities leave room for Safety above Motion and Delivery/Comm below it (steps 2-5).
const uint32_t MOTION_PERIOD_MS = 10;       // Motion runs 100 times per second.
const UBaseType_t MOTION_PRIORITY = 3;      // Safety will be 4, Delivery 2, Comm 1
const BaseType_t MOTION_CORE = 1;
const uint32_t MOTION_STACK = 4096;         // bytes on ESP32 FreeRTOS

// Task handle for the motion task in case it needs to be referenced later
TaskHandle_t motionTaskHandle;

// ---------- Motion task ----------
void motionTask(void *param) {
  (void) param;
  const TickType_t period = pdMS_TO_TICKS(MOTION_PERIOD_MS); // 10 ms → 10 ticks (ESP32 tick = 1 ms)
  TickType_t lastWake = xTaskGetTickCount(); // reference point for the schedule
  int lastSteer = 0; // -1 left, 0 straight, +1 right
  TickType_t zeroSince = 0; // tick count when 000 started (tick-count deadline, no millis())
  uint8_t lastPattern = 0b010; 
  int sameCount = 0;
  LineEvent lastReported = EV_NONE; // so each event prints once, not every cycle

  while(1){
    // Read the pattern
    uint8_t p = readPattern();

    // Count consecutive identical reads (used to confirm events)
    if (p == lastPattern) {
      sameCount++;
    } else {
      sameCount = 1;
    }

    // Process the pattern
    switch (p){
      case 0b001 :
        drive(BASE_SPEED,BASE_SPEED - STEER); // Steer right
        lastSteer = 1;
        zeroSince = 0;
        lastReported = EV_NONE; // back on the line: the next event may print again
        break;
      case 0b010 :
        drive(BASE_SPEED, BASE_SPEED); // Straight
        lastSteer = 0;
        zeroSince = 0;
        lastReported = EV_NONE;
        break;
      case 0b100 :
        drive(BASE_SPEED - STEER, BASE_SPEED); // Steer left
        lastSteer = -1;
        zeroSince = 0;
        lastReported = EV_NONE;
        break;
      case 0b000 :
        if (zeroSince == 0){ // 000 just started: start the timer before checking it
          zeroSince = xTaskGetTickCount();
        }
        if (xTaskGetTickCount() - zeroSince > pdMS_TO_TICKS(LOST_MS)){ // current tick - last tick since 000 reading > max tick for line loss
          if (lastReported != EV_LINE_LOST){ // print once
            lastReported = EV_LINE_LOST;
            Serial.printf("event=%s\r\n", eventName(EV_LINE_LOST));
          }
          drive(0,0);
        }
        else{
          switch (lastSteer){
            case 1 :  drive(BASE_SPEED,BASE_SPEED - STEER); break;
            case 0 :  drive(BASE_SPEED, BASE_SPEED); break;
            case -1 : drive(BASE_SPEED - STEER, BASE_SPEED); break;
          }
        }
        break;
      case 0b011 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_BRANCH_RIGHT){ // print once
            lastReported = EV_BRANCH_RIGHT;
            Serial.printf("event=%s\r\n", eventName(EV_BRANCH_RIGHT));
          }
          drive(0,0);
        }
        else{
          drive(BASE_SPEED, BASE_SPEED);
        }
        break;
      case 0b110 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_BRANCH_LEFT){ // print once
            lastReported = EV_BRANCH_LEFT;
            Serial.printf("event=%s\r\n", eventName(EV_BRANCH_LEFT));
          }
          drive(0,0);
        }
        else{
          drive(BASE_SPEED, BASE_SPEED);
        }
        break;
      case 0b111 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_MARK){ // print once
            lastReported = EV_MARK;
            Serial.printf("event=%s\r\n", eventName(EV_MARK));
          }
          drive(0,0);
        }
        else{
          drive(BASE_SPEED, BASE_SPEED);
        }
        break;
      case 0b101 :
        if (lastPattern != 0b101){ // print once
          Serial.print("Invalid state\r\n");
        }
        break;
    }

    lastPattern = p; // remember this read for the next cycle

    vTaskDelayUntil(&lastWake, period);
  }
}

// #####################################################################
// main.cpp (setup / loop)
// #####################################################################
// ---------- Setup / loop ----------
void setup() {
  // Drive every motor pin LOW first (GPIO 12 must not float high after boot).
  drive(0, 0);

  Serial.begin(115200); // reliable baud rate

  lineSensorBegin(); // pinMode INPUT on the 3 IR pins

  Serial.print("Step 1: Motion alone (ESP32 DevKit V1)\r\n");

  xTaskCreatePinnedToCore(motionTask, "Motion", MOTION_STACK, NULL,
                            MOTION_PRIORITY, &motionTaskHandle, MOTION_CORE); // Periodic task
}

void loop() {
  vTaskDelete(NULL);
}
