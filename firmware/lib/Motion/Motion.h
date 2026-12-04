#pragma once
#include <Arduino.h>

// ---------- Tuning ----------
extern const int32_t BASE_SPEED;       // 0..255 PWM
extern const int32_t STEER;            // speed difference when turning to correct drift 
extern const uint32_t LOST_MS;         // maximum amount of time a pattern reading of 000 is accepted before it is considered a line loss
extern const uint8_t EVENT_CONFIRM;    // same event pattern on N reads in a row
extern const bool STOP_ON_EVENT;       // event can be right branch (011), left branch (110), or a mark (111)
extern const bool STOP_ON_MARK;               // WILL BE DELETED LATER
extern const bool LATCH_LINE_LOST;     // true = after LINE_LOST stay stopped until reset
extern const bool DEBUG;               // print a line on every pattern/action change
extern const uint32_t JUNCTION_PAUSE_MS;   // step 1 test: stop this long at a junction, then go straight
extern const uint32_t JUNCTION_IGNORE_MS;  // after resuming, ignore 011/110 this long (still on the junction tape)

// .... CODE BELOW NEEDS REVIEW

// ---------- Drift correction ----------
enum CorrectionMode : uint8_t {
  CORRECT_ROTATE = 0,   // turn: left/right side speed difference (STEER)
  CORRECT_STRAFE = 1,   // slide sideways while driving forward (STRAFE), heading unchanged
  CORRECT_BOTH = 2,     // slide sideways (STRAFE) and turn a little (TURN)
};
extern const CorrectionMode CORRECTION_MODE;
extern const int32_t STRAFE;           // sideways part (PWM) when correcting drift
extern const int32_t TURN;             // turning part (PWM), used only in CORRECT_BOTH
extern const bool STRAFE_SELF_TEST;    // true = at boot slide right 1 s, then left 1 s (check the wheels)

// Drift correction: dir +1 = correct right, -1 = correct left, 0 = straight.
void steer(int dir);

// ---------- Task configuration ----------
// Priorities leave room for Safety above Motion and Delivery/Comm below it (steps 2-5).
extern const uint32_t MOTION_PERIOD_MS;     // Motion runs 100 times per second.
extern const UBaseType_t MOTION_PRIORITY;   // Safety will be 4, Delivery 2, Comm 1
extern const BaseType_t MOTION_CORE;
extern const uint32_t MOTION_STACK;         // bytes on ESP32 FreeRTOS
extern const uint32_t BRAKE_MS;   // counter-slide on reaching the line, 0 = off

// Task handle for the motion task in case it needs to be referenced later
extern TaskHandle_t motionTaskHandle;

// ---------- Task prototypes ----------
void motionTask(void *param);
