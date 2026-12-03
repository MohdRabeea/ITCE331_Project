#include <Arduino.h>

// Shared modules (firmware/lib/):
//   Motors     - Motor struct, FR/FL/RR/RL, STRAFE_DIR, setMotor(), drive(), driveMecanum()
//   LineSensor - IR_PINS, LINE_LEVEL, lineSensorBegin(), readPattern()
//   Events     - LineEvent enum, eventName()
//   Motion     - tuning, CorrectionMode, steer(), task constants, motionTaskHandle, motionTask()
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
  Serial.printf("LINE_LEVEL=%s BASE_SPEED=%d STEER=%d LOST_MS=%lu EVENT_CONFIRM=%d STOP_ON_EVENT=%d STOP_ON_MARK=%d LATCH=%d\r\n",
                LINE_LEVEL == HIGH ? "HIGH" : "LOW", (int)BASE_SPEED, (int)STEER,
                (unsigned long)LOST_MS, EVENT_CONFIRM, STOP_ON_EVENT, STOP_ON_MARK, LATCH_LINE_LOST);
  Serial.printf("Trim FL=%d FR=%d RL=%d RR=%d\r\n", FL.trim, FR.trim, RL.trim, RR.trim);
  Serial.printf("CORRECTION_MODE=%s STRAFE=%d TURN=%d STRAFE_DIR=%d\r\n",
                CORRECTION_MODE == CORRECT_ROTATE ? "ROTATE" : CORRECTION_MODE == CORRECT_STRAFE ? "STRAFE" : "BOTH",
                (int)STRAFE, (int)TURN, STRAFE_DIR);

  // Optional wheel check before line following: slide right, then left, then stop.
  if (STRAFE_SELF_TEST) {
    Serial.print("Strafe self-test: right 1 s, left 1 s\r\n");
    driveMecanum(0, BASE_SPEED, 0);
    delay(1000);
    driveMecanum(0, -BASE_SPEED, 0);
    delay(1000);
    drive(0, 0);
  }

  xTaskCreatePinnedToCore(motionTask, "Motion", MOTION_STACK, NULL,
                            MOTION_PRIORITY, &motionTaskHandle, MOTION_CORE); // Periodic task
}

void loop() {
  vTaskDelete(NULL);
}
