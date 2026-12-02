#pragma once
#include <Arduino.h>

// ---------- Tuning ----------
extern const int32_t BASE_SPEED;       // 0..255 PWM; NFR-03 target is 0.2 m/s
extern const int32_t STEER;            // speed difference when correcting drift (50 was too weak on the floor)
extern const uint32_t LOST_MS;         // 000 longer than this = line lost (FR-18); lower it if it runs too far
extern const uint8_t EVENT_CONFIRM;    // same event pattern on N reads in a row (2 confirmed drift as junctions)
extern const bool STOP_ON_EVENT;       // false = keep driving straight after an event (floor runs),
                                       // true = stop on a confirmed event (Wokwi checks)
extern const bool LATCH_LINE_LOST;     // true = after LINE_LOST stay stopped until reset (EN button),
                                       // even if the sensors see tape again (FR-18 fault state)
extern const bool DEBUG;               // print a line on every pattern/action change (not every cycle)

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
