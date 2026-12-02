#include "Motion.h"
#include "Motors.h"
#include "LineSensor.h"
#include "Events.h"

// ---------- Tuning ----------
const int32_t BASE_SPEED = 150;                  // 0..255 PWM; NFR-03 target is 0.2 m/s
const int32_t STEER = 50;                        // speed difference when correcting drift
const uint32_t LOST_MS = 300;                    // 000 longer than this = line lost (FR-18)
const uint8_t EVENT_CONFIRM = 2;                 // same event pattern on N reads in a row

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

  while(1){
    // Read the pattern
    uint8_t p = readPattern();

    // Count consecutive identical reads (used to confirm events)
    if (p == lastPattern) {
      sameCount++;
    } else {
      sameCount = 1;
    }

    // Process the pattern
    switch (p){
      case 0b001 :
        drive(BASE_SPEED,BASE_SPEED - STEER); // Steer right
        lastSteer = 1;
        zeroSince = 0;
        lastReported = EV_NONE; // back on the line: the next event may print again
        break;
      case 0b010 :
        drive(BASE_SPEED, BASE_SPEED); // Straight
        lastSteer = 0;
        zeroSince = 0;
        lastReported = EV_NONE;
        break;
      case 0b100 :
        drive(BASE_SPEED - STEER, BASE_SPEED); // Steer left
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
        }
        else{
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
          drive(0,0);
        }
        else{
          drive(BASE_SPEED, BASE_SPEED);
        }
        break;
      case 0b110 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_BRANCH_LEFT){ // print once
            lastReported = EV_BRANCH_LEFT;
            Serial.printf("event=%s\r\n", eventName(EV_BRANCH_LEFT));
          }
          drive(0,0);
        }
        else{
          drive(BASE_SPEED, BASE_SPEED);
        }
        break;
      case 0b111 :
        zeroSince = 0;
        if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_MARK){ // print once
            lastReported = EV_MARK;
            Serial.printf("event=%s\r\n", eventName(EV_MARK));
          }
          drive(0,0);
        }
        else{
          drive(BASE_SPEED, BASE_SPEED);
        }
        break;
      case 0b101 :
        if (lastPattern != 0b101){ // print once
          Serial.print("Invalid state\r\n");
        }
        break;
    }

    lastPattern = p; // remember this read for the next cycle

    vTaskDelayUntil(&lastWake, period);
  }
}
