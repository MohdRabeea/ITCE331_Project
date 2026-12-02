#include <Arduino.h>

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
