#include <Arduino.h>
#include <freertos/semphr.h>
// =====================================================================
// Step 2: Safety alone (Implementation plan, "Mohamed's Tasks.md")
// ---------------------------------------------------------------------
// Safety task pinned to core 1, woken every 50 ms (20 Hz) by vTaskDelayUntil:
// read the HC-SR04. When an obstacle is too close, it gives a binary semaphore
// that wakes a dummy task, which prints "STOP".
// The dummy task stands in for Motion; in step 3 Motion takes the semaphore
// instead and the obstacle flag is added. No queues, no motors moving yet.
//
// Dec 10 changes reflected here:
//   - E-stop switch dropped (no KCD1, no sense wire): Safety reads only the ultrasonic.
//     GPIO 15 is no longer used.
//   - Ultrasonic servo dropped: the HC-SR04 is fixed facing forward on the second layer.
//     GPIO 32 is free; nothing to attach.
//
// Board: ESP32 DevKit V1 (classic ESP32, 30-pin). Same pins in Wokwi and on the robot.
// Wokwi (diagram.json): HC-SR04 on 33/35 (click it to set the distance).
// The e-stop slide switch on GPIO 15 is still in the diagram but unused.
//
// Check for this step (Wokwi, then on the robot):
//   - Distance < OBSTACLE_CM (20 cm) -> "STOP" within one Safety cycle (50 ms).
//   - Distance >= CLEAR_CM (25 cm)   -> no "STOP" (and "CLEAR" if you print one).
//
// Scaffolding (pins, ultrasonic helper, semaphore, task creation) is done.
// Safety logic in safetyTask(): give once when a stop starts, CLEAR once when it ends.
// =====================================================================

// Shared modules (firmware/lib/):
//   Motors - only used to hold every motor pin LOW (no driving in this step)
#include "Motors.h"


// ---------- Task prototypes ----------
void safetyTask(void *param);
void stopListenerTask(void *param);

// ---------- Pins ----------
const uint8_t TRIG_PIN = 33;
const uint8_t ECHO_PIN = 35;   // input-only. needs a 5 V -> 3.3 V divider

// ---------- Thresholds ----------
const long OBSTACLE_CM = 20;           // stop when an obstacle is closer than this (FR-19, NFR-04)
const long CLEAR_CM = 25;              // obstacle gone only at this distance or more (hysteresis: no
                                       // stop/go chatter when something sits right at 20 cm)
const unsigned long ECHO_TIMEOUT_US = 6000;  // 6 ms ~ 1 m range; no echo = clear

// ---------- Task configuration ----------
// Safety is the highest priority on core 1 (Motion 3, Delivery 2).
const uint32_t SAFETY_PERIOD_MS = 50;       // Safety runs 20 times per second.
const UBaseType_t SAFETY_PRIORITY = 4;
const BaseType_t SAFETY_CORE = 1;
const uint32_t SAFETY_STACK = 4096;         // bytes on ESP32 FreeRTOS

// Dummy stop listener: same priority and core as Motion, which replaces it in step 3.
const UBaseType_t STOP_LISTENER_PRIORITY = 3;
const BaseType_t STOP_LISTENER_CORE = 1;
const uint32_t STOP_LISTENER_STACK = 4096;

// Task handles in case they need to be referenced later
TaskHandle_t safetyTaskHandle;
TaskHandle_t stopListenerTaskHandle;

// ---------- Semaphore ----------
// Binary semaphore: Safety gives it to wake the stop listener (Motion from step 3) fast.
// It holds at most one "give": giving again before it is taken changes nothing.
SemaphoreHandle_t stopSemaphore;

// ---------- Ultrasonic ----------
// Returns the distance in cm, or 999 when there is no echo (nothing within range).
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

// ---------- Setup / loop ----------
void setup() {
  // Every motor pin OUTPUT + LOW first (GPIO 12 must not float high after boot).
  initMotorPins();
  drive(0, 0);

  Serial.begin(115200); // reliable baud rate

  pinMode(TRIG_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  pinMode(ECHO_PIN, INPUT);

  Serial.print("Step 2: Safety alone (ESP32 DevKit V1)\r\n");
  Serial.printf("OBSTACLE_CM=%ld CLEAR_CM=%ld SAFETY_PERIOD_MS=%lu\r\n",
                OBSTACLE_CM, CLEAR_CM, (unsigned long)SAFETY_PERIOD_MS);

  // Create the semaphore before any task that uses it.
  stopSemaphore = xSemaphoreCreateBinary(); // starts empty: nothing to take until Safety gives
  if (stopSemaphore == NULL) {
    Serial.print("ERROR: stop semaphore not created\r\n");
    return;
  }

  // Listener first, so it is already waiting when Safety starts.
  xTaskCreatePinnedToCore(stopListenerTask, "StopListener", STOP_LISTENER_STACK, NULL,
                            STOP_LISTENER_PRIORITY, &stopListenerTaskHandle, STOP_LISTENER_CORE); // Aperiodic task
  xTaskCreatePinnedToCore(safetyTask, "Safety", SAFETY_STACK, NULL,
                            SAFETY_PRIORITY, &safetyTaskHandle, SAFETY_CORE); // Periodic task
}

void loop() {
  vTaskDelete(NULL);
}

// ---------- Safety task ----------
void safetyTask(void *param) {
  (void) param;
  const TickType_t period = pdMS_TO_TICKS(SAFETY_PERIOD_MS); // 50 ms → 50 ticks (ESP32 tick = 1 ms)
  TickType_t lastWake = xTaskGetTickCount(); // reference point for the schedule

  // State kept between cycles: is a stop already signalled? Starts false: Safety is periodic
  // (woken every 50 ms by the timer), not woken by an obstacle, so nothing is known yet.
  bool obstacle = false;

  while(1){
    long cm = readDistanceCm();

    if (!obstacle && cm < OBSTACLE_CM) {          // a stop starts: signal it once
      obstacle = true;
      xSemaphoreGive(stopSemaphore);              // wake the listener (Motion in step 3)
    } else if (obstacle && cm >= CLEAR_CM) {      // the stop ends: obstacle gone
      obstacle = false;
      Serial.print("CLEAR\r\n");
    }
    // Between OBSTACLE_CM and CLEAR_CM (20-25 cm): no change (hysteresis).
    // In step 3 Motion checks this obstacle flag before every motor write, so the robot stays
    // stopped while it holds; the semaphore only has to wake Motion when a stop starts.

    // Wiring check (temporary): uncomment to see every reading (20 lines per second).
    // Serial.printf("%ld cm\r\n", cm);

    vTaskDelayUntil(&lastWake, period);
  }
}

// ---------- Stop listener task (dummy, replaced by Motion in step 3) ----------
void stopListenerTask(void *param) {
  (void) param;
  while(1){
    // Blocked here (uses no CPU) until Safety gives the semaphore.
    if (xSemaphoreTake(stopSemaphore, portMAX_DELAY) == pdTRUE) {
      Serial.print("STOP\r\n");
    }
  }
}
