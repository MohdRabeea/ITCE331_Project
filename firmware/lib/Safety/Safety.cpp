#include "Safety.h"
#include "RobotLog.h"   // logPrintf: Serial + the web log

// Safety logic from step 2 (src/Step2_Safety.cpp), moved into a module for step 3.

// ---------- Pins ----------
const uint8_t TRIG_PIN = 33;
const uint8_t ECHO_PIN = 35;   // input-only. Sensor on 3.3 V (tested Dec 11), so no divider is needed

// ---------- Thresholds ----------
const long OBSTACLE_CM = 20;           // stop when an obstacle is closer than this (FR-19, NFR-04)
const long CLEAR_CM = 25;              // obstacle gone only at this distance or more (hysteresis: no
                                       // stop/go chatter when something sits right at 20 cm)
const unsigned long ECHO_TIMEOUT_US = 6000;  // 6 ms ~ 1 m range; no echo = clear

// ---------- Task configuration ----------
const uint32_t SAFETY_PERIOD_MS = 50;       // Safety runs 20 times per second.
const UBaseType_t SAFETY_PRIORITY = 4;
const BaseType_t SAFETY_CORE = 1;
const uint32_t SAFETY_STACK = 4096;         // bytes on ESP32 FreeRTOS

TaskHandle_t safetyTaskHandle;

// ---------- Shared state ----------
volatile bool obstacle = false;
volatile long lastDistanceCm = 999;
SemaphoreHandle_t stopSemaphore = NULL;

// ---------- Setup ----------
bool safetyBegin() {
  pinMode(TRIG_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  pinMode(ECHO_PIN, INPUT);
  stopSemaphore = xSemaphoreCreateBinary(); // starts empty: nothing to take until Safety gives
  return stopSemaphore != NULL;
}

// ---------- Ultrasonic ----------
long readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  unsigned long us = pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);
  if (us == 0) return 999;  // no echo: treat as clear
  return us / 58;
}

// ---------- Safety task (periodic) ----------
void safetyTask(void *param) {
  (void) param; // I dont need this varibale
  const TickType_t period = pdMS_TO_TICKS(SAFETY_PERIOD_MS); // 50 ms → 50 ticks (ESP32 tick = 1 ms)
  TickType_t lastWake = xTaskGetTickCount(); // reference point for the schedule

  while (1) {
    long cm = readDistanceCm();
    lastDistanceCm = cm;

    if (!obstacle && cm < OBSTACLE_CM) {          // a stop starts: signal it once
      obstacle = true;                            // flag first, so Motion already sees it...
      xSemaphoreGive(stopSemaphore);              // ...then wake Motion's stop task
      logPrintf("OBSTACLE at %ld cm: STOP\r\n", cm);
    } else if (obstacle && cm >= CLEAR_CM) {      // the stop ends: obstacle gone
      obstacle = false;
      logPrintf("CLEAR at %ld cm\r\n", cm);
    }
    // Between OBSTACLE_CM and CLEAR_CM (20-25 cm): no change (hysteresis).

    // Wiring check (temporary): uncomment to see every reading (20 lines per second).
    // logPrintf("%ld cm\r\n", cm);

    vTaskDelayUntil(&lastWake, period);
  }
}
