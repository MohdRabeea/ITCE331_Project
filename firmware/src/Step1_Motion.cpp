#include <Arduino.h>
// =====================================================================
// Step 1: Motion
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
// =====================================================================

// Shared modules (firmware/lib/):
//   Motors     - Motor struct, FR/FL/RR/RL, setMotor(), drive()
//   LineSensor - IR_PINS, LINE_LEVEL, lineSensorBegin(), readPattern()
//   Events     - LineEvent enum, eventName()
//   Motion     - tuning and task constants, motionTaskHandle, motionTask()
#include "Motors.h"
#include "LineSensor.h"
#include "Motion.h"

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
