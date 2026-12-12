#include <Arduino.h>

// =====================================================================
// Delivery robot firmware (steps 1-6, Dec 12). ESP32 DevKit V1 + FreeRTOS.
// Controlled from Talal's website or the robot's own test page: connect to the Wi-Fi network
// "Mecanum_Robot" (password 12345678) and open http://192.168.4.1
//
// Modules (Firmware/lib/), one per subsystem:
//   Motors     - Motor struct, FR/FL/RR/RL, STRAFE_DIR, motor gains, initMotorPins(), setMotor(), drive(), driveMecanum()
//   LineSensor - IR_PINS, lineSensorBegin(), readPattern()
//   Events     - LineEvent enum, eventName()
//   RobotLog   - Serial + web log, website events and alerts
//   Safety     - HC-SR04, obstacle flag, stopSemaphore, safetyTask()
//   Motion     - line following, junction actions, stop hold, manual drive, motionTask(), stopTask()
//   Delivery   - route table, delivery state machine, compartment flow (PIN, collection, loading), deliveryTask()
//   Compartment, Buzzer - Talal's classes: keypad (PCF8574) + LCD on I2C 21/22, latch servo GPIO 32, buzzer GPIO 25
//   Comm       - Wi-Fi access point, web API (Talal's website) + test page, commTask()
//
// Tasks:
//   Task      Core  Priority  Type                         Job
//   Safety    1     4         periodic, 50 ms              ultrasonic -> obstacle flag + stopSemaphore
//   Stop      1     4         aperiodic (stopSemaphore)    motors off the moment an obstacle appears
//   Motion    1     3         periodic, 10 ms              line following, junction actions, stop hold
//   Delivery  1     2         aperiodic (event/cmd queue)  route table, state machine, keypad/LCD/buzzer
//   Comm      0     1         aperiodic (web requests)     website API, test page, log
//
// FreeRTOS objects: motionCmdQueue (Delivery -> Motion), motionEventQueue (Motion -> Delivery),
// deliveryCmdQueue (Comm / Serial -> Delivery), stopSemaphore (Safety -> Stop task, binary),
// mutexes: I2C bus (LCD + keypad), Delivery status snapshot, manual-drive values, log buffer,
// website event/alert lists.
//
// Dec 12 scope: no return trip, no heartbeat (FR-38), no door or item sensor: see Delivery.h.
// The Serial Monitor still accepts the same command letters as a backup.
// =====================================================================

#include "Motors.h"
#include "LineSensor.h"
#include "Events.h"
#include "RobotLog.h"
#include "Safety.h"
#include "Motion.h"
#include "Delivery.h"
#include "Comm.h"

void setup() {
  // Every motor pin OUTPUT + LOW first (GPIO 12 must not float high after boot).
  initMotorPins();
  drive(0, 0);

  Serial.begin(115200); // reliable baud rate
  logBegin();           // log + website event/alert mutexes, before anything is printed

  lineSensorBegin();    // pinMode INPUT on the 3 IR pins

  // Queues, semaphore and mutexes before the tasks that use them.
  // deliveryBegin() also starts I2C and the compartment (servo attached and locked) BEFORE Wi-Fi starts.
  if (!safetyBegin() || !motionBegin() || !deliveryBegin()) {
    logPrint("ERROR: a queue, semaphore or mutex could not be created\r\n");
    return;
  }

  logPrint("Delivery robot: Motion + Safety + Delivery (+ compartment) + Comm (ESP32 DevKit V1)\r\n");
  logPrintf("Safety: OBSTACLE_CM=%ld CLEAR_CM=%ld SAFETY_PERIOD_MS=%lu BLOCKED_MS=%lu\r\n",
            OBSTACLE_CM, CLEAR_CM, (unsigned long)SAFETY_PERIOD_MS, (unsigned long)BLOCKED_MS);
  logPrintf("BASE_SPEED=%d STRAFE=%d YAW_CORR=%d STRAIGHT_BIAS=%d BRAKE_MS=%lu LOST_MS=%lu EVENT_CONFIRM=%d STRAFE_DIR=%d\r\n",
            (int)BASE_SPEED, (int)STRAFE, (int)YAW_CORR, (int)STRAIGHT_BIAS, (unsigned long)BRAKE_MS,
            (unsigned long)LOST_MS, EVENT_CONFIRM, STRAFE_DIR);
  logPrintf("Turn: ADVANCE_MS=%lu TURN_SPEED=%d TURN_SLOW_SPEED=%d TURN_MIN_MS=%lu EVENT_STOP_MS=%lu\r\n",
            (unsigned long)ADVANCE_MS, (int)TURN_SPEED, (int)TURN_SLOW_SPEED, (unsigned long)TURN_MIN_MS,
            (unsigned long)EVENT_STOP_MS);
  logPrintf("Motors: RL_REVERSE_GAIN=%.2f SLOW_PAIR_GAIN=%.2f MIN_PWM=%d\r\n",
            RL_REVERSE_GAIN, SLOW_PAIR_GAIN, MIN_PWM);

  commBegin();          // Wi-Fi access point + web routes

  // Stop task first, so it is already waiting on the semaphore when Safety starts
  xTaskCreatePinnedToCore(stopTask, "Stop", STOP_TASK_STACK, NULL,
                          STOP_TASK_PRIORITY, &stopTaskHandle, STOP_TASK_CORE);    // Aperiodic task
  xTaskCreatePinnedToCore(safetyTask, "Safety", SAFETY_STACK, NULL,
                          SAFETY_PRIORITY, &safetyTaskHandle, SAFETY_CORE);        // Periodic task
  xTaskCreatePinnedToCore(motionTask, "Motion", MOTION_STACK, NULL,
                          MOTION_PRIORITY, &motionTaskHandle, MOTION_CORE);        // Periodic task
  xTaskCreatePinnedToCore(deliveryTask, "Delivery", DELIVERY_STACK, NULL,
                          DELIVERY_PRIORITY, &deliveryTaskHandle, DELIVERY_CORE);  // Event-driven task
  xTaskCreatePinnedToCore(commTask, "Comm", COMM_STACK, NULL,
                          COMM_PRIORITY, &commTaskHandle, COMM_CORE);              // Event-driven task

  logPrint("Ready. Commands: website, test page (http://192.168.4.1) or Serial letters A B C F R L U W D X P Q K O H\r\n");
}

void loop() {
  vTaskDelete(NULL);
}
