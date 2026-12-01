#include <Arduino.h>

// =====================================================================
// Step 1: Motion alone (Implementation plan, "Mohamed's Tasks.md")
// ---------------------------------------------------------------------
// One FreeRTOS task pinned to core 1, woken every 10 ms by vTaskDelayUntil:
// read the 3 IR sensors, steer, detect events, print them.
// No queues, no semaphores, no other tasks yet (those come in steps 2-4).
//
// Board: ESP32 DevKit V1 (classic ESP32, 30-pin). Same pins in Wokwi and on the robot.
// Wokwi (diagram.json): LEDs stand in for the L298N IN pins, slide switches for the IR sensors.
//
// Wokwi check for this step:
//   - Switch patterns 010 / 100 / 001 / 000 give the right motor LEDs.
//   - Each event (011, 110, 111, line lost) prints ONCE when it appears,
//     not every 10 ms while it holds.
//
// Scaffolding (pins, motor/IR helpers, task creation) is done.
// The control logic inside motionTask() is yours: see the TODO block.
// =====================================================================

// ---------- Pins (from the brief) ----------
// Motors: {IN forward, IN reverse}. If a real wheel spins backwards, swap its two pins here.
const uint8_t FR[2] = {12, 13};  // A: front-right  (GPIO 12 must stay LOW at boot)
const uint8_t FL[2] = {27, 26};  // B: front-left
const uint8_t RR[2] = {2, 4};    // C: rear-right   (GPIO 2 must be LOW while uploading)
const uint8_t RL[2] = {16, 17};  // D: rear-left

// IR sensors, left -> right (3-sensor setup). 39 and 36 are input-only, no pull-ups.
// Polled from the Motion task only: no interrupts on 36/39 (they glitch while Wi-Fi is active).
const uint8_t IR_PINS[3] = {18, 39, 36};
// Level a sensor outputs over the tape. KY-033 is usually HIGH on black; confirm on the real module.
const int LINE_LEVEL = HIGH;

// ---------- Geometry (brief, "Track and line following") ----------
// Tape 20.3 mm, sensors 20.1 mm apart centre-to-centre, 17 mm above the floor.
// Spacing is slightly less than the tape, so drifting can briefly read 011/110:
// events must be confirmed on EVENT_CONFIRM consecutive reads before acting.

// ---------- Tuning (starting values, tune on the floor) ----------
const int BASE_SPEED = 150;                 // 0..255 PWM; NFR-03 target is 0.2 m/s
const int STEER = 100;                      // speed difference when correcting drift
const uint32_t LOST_MS = 300;               // 000 longer than this = line lost (FR-18)
const int EVENT_CONFIRM = 2;                // same event pattern on N reads in a row

// ---------- Task configuration (brief, "Firmware structure") ----------
// Priorities leave room for Safety above Motion and Delivery/Comm below it (steps 2-5).
const uint32_t MOTION_PERIOD_MS = 10;
const UBaseType_t MOTION_PRIORITY = 3;      // Safety will be 4, Delivery 2, Comm 1
const BaseType_t MOTION_CORE = 1;
const uint32_t MOTION_STACK = 4096;         // bytes on ESP32 FreeRTOS

TaskHandle_t motionTaskHandle = nullptr;

// ---------- Events Motion reports (to Delivery from step 4 on; printed for now) ----------
enum LineEvent : uint8_t {
  EV_NONE = 0,
  EV_BRANCH_RIGHT,  // 011: right branch or right-hand corner
  EV_BRANCH_LEFT,   // 110: left branch
  EV_MARK,          // 111: room / station mark (or a T met from its stem on the way back)
  EV_LINE_LOST,     // 000 for longer than LOST_MS
};

const char *eventName(LineEvent e) {
  switch (e) {
    case EV_BRANCH_RIGHT: return "BRANCH_RIGHT";
    case EV_BRANCH_LEFT:  return "BRANCH_LEFT";
    case EV_MARK:         return "MARK";
    case EV_LINE_LOST:    return "LINE_LOST";
    default:              return "NONE";
  }
}

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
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

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right) {
  setMotor(FL, left);
  setMotor(RL, left);
  setMotor(FR, right);
  setMotor(RR, right);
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

// ---------- Motion task ----------
void motionTask(void *param) {
  const TickType_t period = pdMS_TO_TICKS(MOTION_PERIOD_MS);
  TickType_t lastWake = xTaskGetTickCount();

  // TODO(Mohammed): state that must survive between cycles, e.g.
  //   int lastSteer;            // -1 left, 0 straight, +1 right
  //   TickType_t zeroSince;     // tick count when 000 started (tick-count deadline, no millis())
  //   uint8_t lastPattern; int sameCount;
  //   LineEvent lastReported;   // so each event prints once, not every cycle

  for (;;) {
    // TODO(Mohammed): one 10 ms cycle of line following.
    //  1. uint8_t p = readPattern();
    //  2. 010 -> straight; 100 -> steer left; 001 -> steer right (remember lastSteer).
    //  3. 000 -> keep lastSteer; if it lasts longer than LOST_MS -> EV_LINE_LOST and stop.
    //     Compare ticks: (xTaskGetTickCount() - zeroSince) > pdMS_TO_TICKS(LOST_MS).
    //  4. 011 / 110 / 111 -> event only after EVENT_CONFIRM consecutive identical reads.
    //     Until confirmed, keep driving straight (it may be a drift blip).
    //  5. Print an event once, on the cycle it is first confirmed:
    //       Serial.printf("event=%s\r\n", eventName(ev));
    //     and not again until the pattern has changed.
    //  6. What the motors do on a confirmed event is your call for this step
    //     (stop, or keep going straight). In step 4, Delivery's command decides it.
    //  7. drive(left, right);
    //  101 cannot happen on this track: treat it as invalid (stop or ignore).
    //  Keep Serial output to events only; printing every cycle will overrun 10 ms.

    vTaskDelayUntil(&lastWake, period);
  }
}

void setup() {
  // Drive every motor pin LOW first (GPIO 12 must not float high after boot).
  drive(0, 0);

  Serial.begin(115200);
  for (int i = 0; i < 3; i++) pinMode(IR_PINS[i], INPUT);

  Serial.print("Step 1: Motion alone (ESP32 DevKit V1)\r\n");

  BaseType_t ok = xTaskCreatePinnedToCore(motionTask, "Motion", MOTION_STACK, nullptr,
                                          MOTION_PRIORITY, &motionTaskHandle, MOTION_CORE);
  if (ok != pdPASS) {
    Serial.print("ERROR: Motion task not created\r\n");
  }
}

void loop() {
  // All work happens in FreeRTOS tasks; remove the Arduino loop task.
  vTaskDelete(nullptr);
}
