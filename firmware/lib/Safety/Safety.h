#pragma once
#include <Arduino.h>

// =====================================================================
// Safety: forward obstacle detection (step 2, joined with Motion in step 3).
// Safety task (periodic, 50 ms): reads the HC-SR04 (fixed, facing forward). When an obstacle comes
// closer than OBSTACLE_CM it sets the obstacle flag and gives stopSemaphore once. When the obstacle
// is at CLEAR_CM or more it clears the flag.
// Safety only DETECTS. Motion ACTS (it owns the motors): its stop task sleeps on stopSemaphore and
// stops the motors at once, and motionTask holds the stop while the flag is set (see Motion.h).
// So Motion depends on Safety, never the other way round.
// =====================================================================

// ---------- Pins ----------
extern const uint8_t TRIG_PIN;           // 33
extern const uint8_t ECHO_PIN;           // 35 (input-only). Sensor powered from 3.3 V, so ECHO is 3.3 V

// ---------- Thresholds ----------
extern const long OBSTACLE_CM;           // stop when an obstacle is closer than this (FR-19, NFR-04)
extern const long CLEAR_CM;              // obstacle gone only at this distance or more (hysteresis)
extern const unsigned long ECHO_TIMEOUT_US;  // no echo within this time = clear

// ---------- Task configuration ----------
extern const uint32_t SAFETY_PERIOD_MS;  // Safety runs 20 times per second
extern const UBaseType_t SAFETY_PRIORITY;    // 4: highest on core 1 (Motion 3, Delivery 2)
extern const BaseType_t SAFETY_CORE;
extern const uint32_t SAFETY_STACK;

extern TaskHandle_t safetyTaskHandle;

// ---------- Shared with Motion ----------
// true while an obstacle is ahead. Written only by the Safety task, read by Motion every cycle.
// A single bool is read and written in one step, so no mutex is needed; volatile makes every
// read fetch the current value.
extern volatile bool obstacle;
extern volatile long lastDistanceCm;    // last reading, for prints and the status message (999 = no echo)

// Binary semaphore: Safety gives it once when a stop starts, to wake Motion's stop task.
extern SemaphoreHandle_t stopSemaphore;

// ---------- Functions ----------
// Pins + semaphore. Call in setup() before creating the tasks. Returns false if the semaphore failed.
bool safetyBegin();

// Distance in cm, or 999 when there is no echo (nothing within range). Blocks up to ECHO_TIMEOUT_US.
long readDistanceCm();

// ---------- Task prototypes ----------
void safetyTask(void *param);   // periodic, 50 ms
