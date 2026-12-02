#include <Arduino.h>
// =====================================================================
// Step 2: Safety alone (Implementation plan, "Mohamed's Tasks.md")
// ---------------------------------------------------------------------
// Safety task pinned to core 1, woken every 50 ms (20 Hz) by vTaskDelayUntil:
// read the HC-SR04 and the e-stop switch. When either says stop, it gives a
// binary semaphore that wakes a dummy task, which prints "STOP".
// The dummy task stands in for Motion; in step 3 Motion takes the semaphore
// instead and the stop flags are added. No queues, no motors moving yet.
//
// Board: ESP32 DevKit V1 (classic ESP32, 30-pin). Same pins in Wokwi and on the robot.
// Wokwi (diagram.json): HC-SR04 on 33/35 (click it to set the distance),
// slide switch on GPIO 15 for the e-stop (left = released, right = pressed).
//
// Wokwi check for this step:
//   - Distance < 20 cm  -> "STOP" within one Safety cycle (50 ms).
//   - E-stop switch off -> "STOP" within one Safety cycle.
//   - Distance >= 20 cm and e-stop released -> no "STOP".
//
// Scaffolding (pins, ultrasonic helper, semaphore, task creation) is done.
// The Safety logic inside safetyTask() is yours: see the TODO block.
// =====================================================================

// Shared modules (firmware/lib/):
//   Motors - only used to hold every motor pin LOW (no driving in this step)
#include "Motors.h"

// ---------- Task prototypes ----------
void safetyTask(void *param);
void stopListenerTask(void *param);

// ---------- Pins ----------
const uint8_t TRIG_PIN = 33;
const uint8_t ECHO_PIN = 35;   // input-only. Real robot: needs a 5 V -> 3.3 V divider

// E-stop sense (FR-37): HIGH = released. The KCD1 switch cuts motor power in hardware
// (NFR-08); this pin only tells the firmware so it can enter the fault state.
// GPIO 15 toggles at boot, so only read it after setup().
// Real robot: confirm the sense wiring with Jaafer. If the wire can come loose, a
// pull-down (INPUT_PULLDOWN) makes a broken wire read as "pressed" (fail-safe).
const uint8_t ESTOP_PIN = 15;
const int ESTOP_RELEASED = HIGH;

// ---------- Thresholds ----------
const long OBSTACLE_CM = 20;           // stop when an obstacle is closer than this (FR-19, NFR-04)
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
  // Drive every motor pin LOW first (GPIO 12 must not float high after boot).
  drive(0, 0);

  Serial.begin(115200); // reliable baud rate

  pinMode(TRIG_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  pinMode(ECHO_PIN, INPUT);
  pinMode(ESTOP_PIN, INPUT);

  Serial.print("Step 2: Safety alone (ESP32 DevKit V1)\r\n");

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

  // TODO(Mohammed): state that must survive between cycles, if you need any
  //   (e.g. whether a stop was already signalled, so you can give once per new stop).

  while(1){
    // TODO(Mohammed): one 50 ms Safety cycle.
    //  1. long cm = readDistanceCm();
    //  2. bool estopPressed = digitalRead(ESTOP_PIN) != ESTOP_RELEASED;
    //  3. Obstacle closer than OBSTACLE_CM, or e-stop pressed -> xSemaphoreGive(stopSemaphore);
    //  4. Decide: give on every cycle while the reason holds, or only when a stop starts.
    //     Either passes this step's check; in step 3 the stop flags (not the semaphore)
    //     keep Motion stopped while a reason holds, so the semaphore only needs to wake it.
    //  5. Optional for testing: print the distance, but not every cycle (it floods Serial).
    //  readDistanceCm() can block up to ECHO_TIMEOUT_US (6 ms), well inside 50 ms.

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
