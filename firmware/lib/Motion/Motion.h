#pragma once
#include <Arduino.h>

// ---------- Tuning ----------
extern const int32_t BASE_SPEED;       // 0..255 PWM
extern const uint32_t LOST_MS;         // maximum amount of time a pattern reading of 000 is accepted before it is considered a line loss
extern const uint8_t EVENT_CONFIRM;    // same event pattern on N reads in a row
extern const bool STOP_ON_EVENT;       // event can be right branch (011), left branch (110), or a mark (111)
extern const bool STOP_ON_MARK;               // WILL BE DELETED LATER
extern const bool LATCH_LINE_LOST;     // true = after LINE_LOST stay stopped until reset
extern const bool DEBUG;               // print a line on every pattern/action change
extern const uint32_t JUNCTION_PAUSE_MS;   // step 1 test: stop this long at a junction, then go straight
extern const uint32_t SWEEP_FIRST_MS;      // 000 with no known side: sweep one way this long, then the other 2x, then back
extern const uint32_t BRAKE_MS;            // counter-slide on reaching the line, 0 = off
extern const uint32_t JUNCTION_IGNORE_MS;  // after resuming, ignore 011/110/111 this long (still on the junction tape)

// .... CODE BELOW NEEDS REVIEW

// ---------- Drift correction (mecanum strafe) ----------
extern const int32_t STRAFE;           // sideways part (PWM) when correcting drift
extern const int32_t STRAIGHT_BIAS;    // constant slide (PWM), + = right: cancels the robot's drift

// Drift correction: dir +1 = slide right, -1 = slide left, 0 = straight.
void steer(int dir);

// ---------- Task configuration ----------
// Priorities leave room for Safety above Motion and Delivery/Comm below it (steps 2-5).
extern const uint32_t MOTION_PERIOD_MS;     // Motion runs 100 times per second.
extern const UBaseType_t MOTION_PRIORITY;   // Safety will be 4, Delivery 2, Comm 1
extern const BaseType_t MOTION_CORE;
extern const uint32_t MOTION_STACK;         // bytes on ESP32 FreeRTOS

// Task handle for the motion task in case it needs to be referenced later
extern TaskHandle_t motionTaskHandle;

// ---------- Task prototypes ----------
void motionTask(void *param);