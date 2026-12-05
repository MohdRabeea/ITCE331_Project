#include <Arduino.h>

// Shared modules (firmware/lib/):
//   Motors     - Motor struct, FR/FL/RR/RL, STRAFE_DIR, setMotor(), drive(), driveMecanum()
//   LineSensor - IR_PINS, lineSensorBegin(), readPattern()
//   Events     - LineEvent enum, eventName()
//   Motion     - tuning, steer(), task constants, motionTaskHandle, motionTask()
#include "Motors.h"
#include "LineSensor.h"
#include "Motion.h"

// ---------- Setup / loop ----------
void setup() {
  // Drive every motor pin LOW first (GPIO 12 must not float high after boot).
  drive(0, 0);

  Serial.begin(115200); // reliable baud rate

  lineSensorBegin(); // pinMode INPUT on the 3 IR pins

  Serial.print("Step 1: Motion alone B(ESP32 DevKit V1)\r\n");
  Serial.printf("BASE_SPEED=%d STRAFE=%d STRAIGHT_BIAS=%d BRAKE_MS=%lu LOST_MS=%lu EVENT_CONFIRM=%d\r\n",
                (int)BASE_SPEED, (int)STRAFE, (int)STRAIGHT_BIAS, (unsigned long)BRAKE_MS,
                (unsigned long)LOST_MS, EVENT_CONFIRM);
  Serial.printf("STOP_ON_EVENT=%d STOP_ON_MARK=%d LATCH=%d JUNCTION_PAUSE_MS=%lu STRAFE_DIR=%d\r\n",
                STOP_ON_EVENT, STOP_ON_MARK, LATCH_LINE_LOST,
                (unsigned long)JUNCTION_PAUSE_MS, STRAFE_DIR);

  xTaskCreatePinnedToCore(motionTask, "Motion", MOTION_STACK, NULL,
                            MOTION_PRIORITY, &motionTaskHandle, MOTION_CORE); // Periodic task
}

void loop() {
  vTaskDelete(NULL);
}