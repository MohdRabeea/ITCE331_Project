// =====================================================================
// Step1_Motion.ino: Arduino IDE version of firmware/src/main.cpp (Step 1: Motion alone)
// ---------------------------------------------------------------------
// Generated from commit 221db8a: firmware/src/main.cpp + lib/Motors, lib/LineSensor,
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
//          With LATCH_LINE_LOST = true it stays stopped until reset, even if it sees tape again.
//   011 / 110 -> steers right / left like 001 / 100 (with 20.1 mm spacing on 20.3 mm tape these
//               are mostly drift). Held for EVENT_CONFIRM reads -> also prints the event once.
//   111 held -> prints event=MARK once, then drives straight (STOP_ON_EVENT = false) or stops (true).
//   Sensors output HIGH over the tape (inferred from the floor test log on Dec 2).
//   DEBUG = true prints one line whenever the pattern or the action changes:
//     t=<ms> raw=<L C R pin levels> p=<pattern> n=<same reads> -> <action> L=<left PWM> R=<right PWM>
//   A wheel turning backwards on "forward" -> swap its two pins in the Motors section.
// =====================================================================
#include <Arduino.h>
#include <string.h>  // strcmp for the debug print

// #####################################################################
// Motors
// #####################################################################
// ---------- Pins ----------
// Motors: {IN forward, IN reverse}.
struct Motor {
  uint8_t fwd;
  uint8_t rev;
  int trim;   // extra PWM for a weaker motor, added only while it moves (0 stays 0)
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

// Last values sent to drive(), kept for the debug print.
extern int cmdLeft;
extern int cmdRight;

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right);
// ---------- Pins ----------
// Motors: {IN forward, IN reverse}.
// {fwd, rev, trim}. Tune trim on the final power setup: drive straight on the floor for ~2 m,
// curves left -> raise FL/RL trim, curves right -> raise FR/RR trim.
const Motor FR = {27, 26, 0};   // A: front-right
const Motor FL = {12, 13, 0};  // B: front-left (slower than the others)
const Motor RR = {2, 4, 0};     // C: rear-right
const Motor RL = {16, 17, 0};   // D: rear-left

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
void setMotor(Motor m, int speed) {
  if (speed > 0) speed += m.trim;        // boost in the direction of motion
  else if (speed < 0) speed -= m.trim;   // 0 stays 0: a stop is always a full stop
  speed = constrain(speed, -255, 255); // bounds the input incase we have a bad value like 300 or −400
  if (speed >= 0) {
    analogWrite(m.rev, 0);
    analogWrite(m.fwd, speed);
  } else {
    analogWrite(m.fwd, 0);
    analogWrite(m.rev, -speed);
  }
}

// Last values sent to drive(), kept for the debug print.
int cmdLeft = 0;
int cmdRight = 0;

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right) {
  cmdLeft = left;
  cmdRight = right;
  setMotor(FL, left);   // FL's extra speed now comes from its trim in setMotor()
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

// Level a sensor outputs over the tape. The floor test log (Dec 2) shows our KY-033 modules
// output HIGH over the tape: with LOW, the centred tape read as 101.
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
const int32_t BASE_SPEED = 140;                  // 0..255 PWM; NFR-03 target is 0.2 m/s
const int32_t STEER = 120;                        // speed difference when correcting drift (50 was too weak on the floor)
const uint32_t LOST_MS = 650;                    // 000 longer than this = line lost (FR-18); lower it if it runs too far
const uint8_t EVENT_CONFIRM = 4;                 // same event pattern on N reads in a row (2 confirmed drift as junctions)
const bool STOP_ON_EVENT = false;                // false = keep driving straight after an event (floor runs),
                                                 // true = stop on a confirmed event (Wokwi checks)
const bool LATCH_LINE_LOST = true;              // true = after LINE_LOST stay stopped until reset (EN button),
                                                 // even if the sensors see tape again (FR-18 fault state)
const bool DEBUG = true;                         // print a line on every pattern/action change (not every cycle)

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
  const char *lastAction = "";      // debug: print only when the action changes
  bool lineLostLatched = false;     // set once LINE_LOST fires (if LATCH_LINE_LOST)

  while(1){
    // Read the pattern
    uint8_t p = readPattern();

    // Count consecutive identical reads (used to confirm events)
    if (p == lastPattern) {
      sameCount++;
    } else {
      sameCount = 1;
    }

    const char *action = "";          // debug: what this cycle decided

    // Line lost and latched: stay stopped whatever the sensors read (reset to clear)
    if (lineLostLatched) {
      drive(0, 0);
      lastPattern = p;
      vTaskDelayUntil(&lastWake, period);
      continue;
    }

    // Process the pattern
    switch (p){
      case 0b001 :
        drive(BASE_SPEED,BASE_SPEED - STEER); // Steer right
        action = "STEER_RIGHT";
        lastSteer = 1;
        zeroSince = 0;
        lastReported = EV_NONE; // back on the line: the next event may print again
        break;
      case 0b010 :
        drive(BASE_SPEED, BASE_SPEED); // Straight
        action = "STRAIGHT";
        lastSteer = 0;
        zeroSince = 0;
        lastReported = EV_NONE;
        break;
      case 0b100 :
        drive(BASE_SPEED - STEER, BASE_SPEED); // Steer left
        action = "STEER_LEFT";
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
          action = "LINE_LOST_STOP";
          if (LATCH_LINE_LOST) {
            lineLostLatched = true;
            Serial.print("Stopped: line lost. Press EN (reset) to restart.\r\n");
          }
        }
        else{
          action = "000_KEEP_LAST_STEER";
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
          if (STOP_ON_EVENT) {
            drive(0,0);
            action = "BRANCH_RIGHT_STOP";
          } else {
            drive(BASE_SPEED, BASE_SPEED - STEER); // 011 is usually drift: correct right (Delivery decides from step 4)
            lastSteer = 1;
            action = "BRANCH_RIGHT_CONTINUE";
          }
        }
        else{
          drive(BASE_SPEED, BASE_SPEED - STEER); // tape under centre + right: robot is left of the line, correct right
          lastSteer = 1;
          action = "BRANCH_RIGHT_UNCONFIRMED";
        }
        break;
      case 0b110 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_BRANCH_LEFT){ // print once
            lastReported = EV_BRANCH_LEFT;
            Serial.printf("event=%s\r\n", eventName(EV_BRANCH_LEFT));
          }
          if (STOP_ON_EVENT) {
            drive(0,0);
            action = "BRANCH_LEFT_STOP";
          } else {
            drive(BASE_SPEED - STEER, BASE_SPEED); // 110 is usually drift: correct left (Delivery decides from step 4)
            lastSteer = -1;
            action = "BRANCH_LEFT_CONTINUE";
          }
        }
        else{
          drive(BASE_SPEED - STEER, BASE_SPEED); // tape under centre + left: robot is right of the line, correct left
          lastSteer = -1;
          action = "BRANCH_LEFT_UNCONFIRMED";
        }
        break;
      case 0b111 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_MARK){ // print once
            lastReported = EV_MARK;
            Serial.printf("event=%s\r\n", eventName(EV_MARK));
          }
          if (STOP_ON_EVENT) {
            drive(0,0);
            action = "MARK_STOP";
          } else {
            drive(BASE_SPEED, BASE_SPEED); // keep going: Delivery decides from step 4 on
            action = "MARK_CONTINUE";
          }
        }
        else{
          drive(BASE_SPEED, BASE_SPEED);
          action = "MARK_UNCONFIRMED";
        }
        break;
      case 0b101 :
        if (lastPattern != 0b101){ // print once
          Serial.print("Invalid state\r\n");
        }
        action = "INVALID_KEEP_LAST";
        break;
    }

    // Debug: one line when the pattern or the action changes (never every cycle)
    if (DEBUG && (p != lastPattern || strcmp(action, lastAction) != 0)) {
      // Raw pin levels back from the pattern: bit 1 = LINE_LEVEL, bit 0 = the opposite
      int rawL = ((p >> 2) & 1) ? LINE_LEVEL : !LINE_LEVEL;
      int rawC = ((p >> 1) & 1) ? LINE_LEVEL : !LINE_LEVEL;
      int rawR = (p & 1) ? LINE_LEVEL : !LINE_LEVEL;
      Serial.printf("t=%lu raw=%d %d %d p=%d%d%d n=%d -> %s L=%d R=%d\r\n",
                    (unsigned long)xTaskGetTickCount(), rawL, rawC, rawR,
                    (p >> 2) & 1, (p >> 1) & 1, p & 1, sameCount, action, cmdLeft, cmdRight);
      lastAction = action;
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
  Serial.printf("LINE_LEVEL=%s BASE_SPEED=%d STEER=%d LOST_MS=%lu EVENT_CONFIRM=%d STOP_ON_EVENT=%d LATCH=%d\r\n",
                LINE_LEVEL == HIGH ? "HIGH" : "LOW", (int)BASE_SPEED, (int)STEER,
                (unsigned long)LOST_MS, EVENT_CONFIRM, STOP_ON_EVENT, LATCH_LINE_LOST);
  Serial.printf("Trim FL=%d FR=%d RL=%d RR=%d\r\n", FL.trim, FR.trim, RL.trim, RR.trim);

  xTaskCreatePinnedToCore(motionTask, "Motion", MOTION_STACK, NULL,
                            MOTION_PRIORITY, &motionTaskHandle, MOTION_CORE); // Periodic task
}

void loop() {
  vTaskDelete(NULL);
}
