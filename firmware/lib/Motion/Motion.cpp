#include "Motion.h"
#include "Motors.h"
#include "LineSensor.h"
#include "Events.h"
#include <string.h>  // strcmp for the debug print

// ---------- Tuning ----------
const int32_t BASE_SPEED = 140;                  // 0..255 PWM; NFR-03 target is 0.2 m/s
const int32_t STEER = 120;                        // speed difference when correcting drift (50 was too weak on the floor)
const uint32_t LOST_MS = 650;                    // 000 longer than this = line lost (FR-18); lower it if it runs too far
const uint8_t EVENT_CONFIRM = 2;                 // same event pattern on N reads in a row (2 confirmed drift as junctions)
const bool STOP_ON_EVENT = false;                // false = keep driving straight after an event (floor runs),
                                                 // true = stop on a confirmed event (Wokwi checks)
const bool STOP_ON_MARK = true;                 // stop on a confirmed 111 (room/station mark), even if STOP_ON_EVENT is false                                                 
const bool LATCH_LINE_LOST = true;              // true = after LINE_LOST stay stopped until reset (EN button),
                                                 // even if the sensors see tape again (FR-18 fault state)
const bool DEBUG = true;                         // print a line on every pattern/action change (not every cycle)

// ---------- Task configuration ----------
// Priorities leave room for Safety above Motion and Delivery/Comm below it (steps 2-5).
const uint32_t MOTION_PERIOD_MS = 10;       // Motion runs 100 times per second.
const UBaseType_t MOTION_PRIORITY = 3;      // Safety will be 4, Delivery 2, Comm 1
const BaseType_t MOTION_CORE = 1;
const uint32_t MOTION_STACK = 4096;         // bytes on ESP32 FreeRTOS

// Task handle for the motion task in case it needs to be referenced later
TaskHandle_t motionTaskHandle;

// ---------- Motion task ----------
void motionTask(void *param) {
  (void) param;
  const TickType_t period = pdMS_TO_TICKS(MOTION_PERIOD_MS); // 10 ms → 10 ticks (ESP32 tick = 1 ms)
  TickType_t lastWake = xTaskGetTickCount(); // reference point for the schedule
  int lastSteer = 0; // -1 left, 0 straight, +1 right
  TickType_t zeroSince = 0; // tick count when 000 started (tick-count deadline, no millis())
  uint8_t lastPattern = 0b010;
  int sameCount = 0;
  LineEvent lastReported = EV_NONE; // so each event prints once, not every cycle
  const char *lastAction = "";      // debug: print only when the action changes
  bool lineLostLatched = false;     // set once LINE_LOST fires (if LATCH_LINE_LOST)

  while(1){
    // Read the pattern
    uint8_t p = readPattern();

    // Count consecutive identical reads (used to confirm events)
    if (p == lastPattern) {
      sameCount++;
    } else {
      sameCount = 1;
    }

    const char *action = "";          // debug: what this cycle decided

    // Line lost and latched: stay stopped whatever the sensors read (reset to clear)
    if (lineLostLatched) {
      drive(0, 0);
      lastPattern = p;
      vTaskDelayUntil(&lastWake, period);
      continue;
    }

    // Process the pattern
    switch (p){
      case 0b001 :
        drive(BASE_SPEED,BASE_SPEED - STEER); // Steer right
        action = "STEER_RIGHT";
        lastSteer = 1;
        zeroSince = 0;
        lastReported = EV_NONE; // back on the line: the next event may print again
        break;
      case 0b010 :
        drive(BASE_SPEED, BASE_SPEED); // Straight
        action = "STRAIGHT";
        lastSteer = 0;
        zeroSince = 0;
        lastReported = EV_NONE;
        break;
      case 0b100 :
        drive(BASE_SPEED - STEER, BASE_SPEED); // Steer left
        action = "STEER_LEFT";
        lastSteer = -1;
        zeroSince = 0;
        lastReported = EV_NONE;
        break;
      case 0b000 :
        if (zeroSince == 0){ // 000 just started: start the timer before checking it
          zeroSince = xTaskGetTickCount();
        }
        if (xTaskGetTickCount() - zeroSince > pdMS_TO_TICKS(LOST_MS)){ // current tick - last tick since 000 reading > max tick for line loss
          if (lastReported != EV_LINE_LOST){ // print once
            lastReported = EV_LINE_LOST;
            Serial.printf("event=%s\r\n", eventName(EV_LINE_LOST));
          }
          drive(0,0);
          action = "LINE_LOST_STOP";
          if (LATCH_LINE_LOST) {
            lineLostLatched = true;
            Serial.print("Stopped: line lost. Press EN (reset) to restart.\r\n");
          }
        }
        else{
          action = "000_KEEP_LAST_STEER";
          switch (lastSteer){
            case 1 :  drive(BASE_SPEED,BASE_SPEED - STEER); break;
            case 0 :  drive(BASE_SPEED, BASE_SPEED); break;
            case -1 : drive(BASE_SPEED - STEER, BASE_SPEED); break;
          }
        }
        break;
      case 0b011 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_BRANCH_RIGHT){ // print once
            lastReported = EV_BRANCH_RIGHT;
            Serial.printf("event=%s\r\n", eventName(EV_BRANCH_RIGHT));
          }
          if (STOP_ON_EVENT) {
            drive(0,0);
            action = "BRANCH_RIGHT_STOP";
          } else {
            drive(BASE_SPEED, BASE_SPEED - STEER); // 011 is usually drift: correct right (Delivery decides from step 4)
            lastSteer = 1;
            action = "BRANCH_RIGHT_CONTINUE";
          }
        }
        else{
          drive(BASE_SPEED, BASE_SPEED - STEER); // tape under centre + right: robot is left of the line, correct right
          lastSteer = 1;
          action = "BRANCH_RIGHT_UNCONFIRMED";
        }
        break;
      case 0b110 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_BRANCH_LEFT){ // print once
            lastReported = EV_BRANCH_LEFT;
            Serial.printf("event=%s\r\n", eventName(EV_BRANCH_LEFT));
          }
          if (STOP_ON_EVENT) {
            drive(0,0);
            action = "BRANCH_LEFT_STOP";
          } else {
            drive(BASE_SPEED - STEER, BASE_SPEED); // 110 is usually drift: correct left (Delivery decides from step 4)
            lastSteer = -1;
            action = "BRANCH_LEFT_CONTINUE";
          }
        }
        else{
          drive(BASE_SPEED - STEER, BASE_SPEED); // tape under centre + left: robot is right of the line, correct left
          lastSteer = -1;
          action = "BRANCH_LEFT_UNCONFIRMED";
        }
        break;
      case 0b111 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_MARK){ // print once
            lastReported = EV_MARK;
            Serial.printf("event=%s\r\n", eventName(EV_MARK));
          }
          if (STOP_ON_EVENT || STOP_ON_MARK) {
            drive(0,0);
            action = "MARK_STOP";
          } else {
            drive(BASE_SPEED, BASE_SPEED); // keep going: Delivery decides from step 4 on
            action = "MARK_CONTINUE";
          }
        }
        else{
          drive(BASE_SPEED, BASE_SPEED);
          action = "MARK_UNCONFIRMED";
        }
        break;
      case 0b101 :
        if (lastPattern != 0b101){ // print once
          Serial.print("Invalid state\r\n");
        }
        action = "INVALID_KEEP_LAST";
        break;
    }

    // Debug: one line when the pattern or the action changes (never every cycle)
    if (DEBUG && (p != lastPattern || strcmp(action, lastAction) != 0)) {
      // Raw pin levels back from the pattern: bit 1 = LINE_LEVEL, bit 0 = the opposite
      int rawL = ((p >> 2) & 1) ? LINE_LEVEL : !LINE_LEVEL;
      int rawC = ((p >> 1) & 1) ? LINE_LEVEL : !LINE_LEVEL;
      int rawR = (p & 1) ? LINE_LEVEL : !LINE_LEVEL;
      Serial.printf("t=%lu raw=%d %d %d p=%d%d%d n=%d -> %s L=%d R=%d\r\n",
                    (unsigned long)xTaskGetTickCount(), rawL, rawC, rawR,
                    (p >> 2) & 1, (p >> 1) & 1, p & 1, sameCount, action, cmdLeft, cmdRight);
      lastAction = action;
    }

    lastPattern = p; // remember this read for the next cycle

    vTaskDelayUntil(&lastWake, period);
  }
}
