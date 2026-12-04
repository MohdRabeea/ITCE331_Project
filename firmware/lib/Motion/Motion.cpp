#include "Motion.h"
#include "Motors.h"
#include "LineSensor.h"
#include "Events.h"
#include <string.h>  // strcmp for the debug print

// ---------- Tuning ----------
const int32_t BASE_SPEED = 100;                  // 0..255 PWM. Can be negative
const int32_t STEER = 80;                        // speed difference when correcting drift
const uint32_t LOST_MS = 800;                    // Maximum amount of time a pattern reading of 000 is accepted before it is considered a line loss
const uint8_t EVENT_CONFIRM = 2;                 // same event pattern on N reads in a row
const bool STOP_ON_EVENT = true;                // Event can be right branch (011), left branch (110), or a mark (111)
const bool STOP_ON_MARK = false;                // true = stop for good on 111. false = treat 111 like a junction
                                                 // (pause, then straight): pattern alone can't tell a junction block from a mark
const bool LATCH_LINE_LOST = true;               // true = after LINE_LOST stay stopped until reset
const bool DEBUG = true;                         // print a line on every pattern/action change
const uint32_t JUNCTION_PAUSE_MS = 3000;         // step 1 test: stop this long at a junction, then go straight
const uint32_t SWEEP_FIRST_MS = 150;             // 000 with no known side: sweep one way this long, then the other 2x, then back
const uint32_t BRAKE_MS = 60;                    // on reaching the line (010) after a slide: slide the other way this long
                                                 // to cancel sideways momentum (less overshoot). 0 = off (old behaviour)
const uint32_t JUNCTION_IGNORE_MS = 600;         // after resuming, ignore 011/110/111 this long (still on the junction tape)

// .... CODE BELOW NEEDS REVIEW

// ---------- Drift correction ----------
const CorrectionMode CORRECTION_MODE = CORRECT_STRAFE;
const int32_t STRAFE = 50;                       // sideways part (PWM) when correcting drift
const int32_t STRAIGHT_BIAS = 4;                 // constant slide (PWM), + = right: cancels the robot's left drift.
                                                 // Tune: in the log, time spent in 001 and 100 should be about equal
const int32_t TURN = 40;                         // turning part (PWM), used only in CORRECT_BOTH
const bool STRAFE_SELF_TEST = false;             // true = at boot slide right 1 s, then left 1 s (check the wheels)

// Drift correction used by motionTask(): dir +1 = correct right (line under the right side),
// -1 = correct left, 0 = straight. CORRECTION_MODE picks turn, slide or both.
void steer(int dir) {
  if (CORRECTION_MODE == CORRECT_ROTATE) {
    if (dir > 0)      drive(BASE_SPEED, BASE_SPEED - STEER); // Steer right
    else if (dir < 0) drive(BASE_SPEED - STEER, BASE_SPEED); // Steer left
    else              drive(BASE_SPEED, BASE_SPEED);         // Straight
  } else if (CORRECTION_MODE == CORRECT_STRAFE) {
    driveMecanum(BASE_SPEED, dir * STRAFE + STRAIGHT_BIAS, 0);
  } else {
    driveMecanum(BASE_SPEED, dir * STRAFE + STRAIGHT_BIAS, dir * TURN);
  }
}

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
  int lastSide = 0;  // outer sensor that last saw the line: -1 left, +1 right, 0 unknown
  int slideDir = 0;   // direction of the last sideways correction (-1 left, +1 right, 0 none): used by the brake
  TickType_t brakeUntil = 0;  // tick-count deadline: end of the counter-slide
  int brakeDir = 0;           // counter-slide direction for the current 010 stretch (0 = no brake)
  int sweepFirst = 1; // 000 sweep: which way to try first (+1 right). After a pause: the side the line was last seen
  TickType_t zeroSince = 0; // tick count when 000 started (tick-count deadline, no millis())
  uint8_t lastPattern = 0b010;
  int sameCount = 0;
  LineEvent lastReported = EV_NONE; // so each event prints once, not every cycle
  const char *lastAction = "";      // debug: print only when the action changes
  bool lineLostLatched = false;     // set once LINE_LOST fires (if LATCH_LINE_LOST)
  bool eventLatched = false;        // set when a junction or mark stops the robot; step 4: Delivery clears it
  bool paused = false;              // stopped at a junction, waiting for pauseUntil
  TickType_t pauseUntil = 0;        // tick-count deadline: end of the junction pause
  TickType_t ignoreUntil = 0;       // tick-count deadline: ignore 011/110/111 until then (leaving the junction)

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

    // Line lost or stopped at a mark: stay stopped whatever the sensors read (reset to clear)
    if (lineLostLatched || eventLatched) {
      drive(0, 0);
      lastPattern = p;
      vTaskDelayUntil(&lastWake, period);
      continue;
    }

    // Paused at a junction: stay stopped until the deadline, then continue straight.
    // (Step 4: Delivery replaces this with a turn / straight command from the route table.)
    if (paused) {
      if ((int32_t)(xTaskGetTickCount() - pauseUntil) >= 0) {
        paused = false;
        sameCount = 1;                // the count built up during the pause must not confirm anything after it
        lastSteer = 0;                // cross the junction straight: forget the correction from before it
        sweepFirst = (lastSide != 0) ? lastSide : 1; // if the line is lost after the junction, search where it was last seen first
        lastSide = 0;
        slideDir = 0;
        zeroSince = 0;
        ignoreUntil = xTaskGetTickCount() + pdMS_TO_TICKS(JUNCTION_IGNORE_MS);
        Serial.print("Resuming: straight across the junction.\r\n");
      } else {
        drive(0, 0);
        lastPattern = p;
        vTaskDelayUntil(&lastWake, period);
        continue;
      }
    }

    // Just left a junction pause: the sensors are still over the junction tape (which can read 011, 110
    // or 111), so these are ignored. Marks are always far from junctions, so no real mark is missed.
    bool ignoreBranches = (int32_t)(xTaskGetTickCount() - ignoreUntil) < 0;

    // Process the pattern
    switch (p){
      case 0b001 :
        steer(1); // Steer right
        action = "STEER_RIGHT";
        lastSteer = 1;
        slideDir = 1;
        lastSide = 1;
        zeroSince = 0;
        lastReported = EV_NONE; // back on the line: the next event may print again
        break;
      case 0b010 :
        if (sameCount == 1) {         // just reached the line: still sliding sideways from the correction
          brakeDir = -slideDir;       // counter-slide briefly so the robot stops on the line instead of passing it
          brakeUntil = xTaskGetTickCount() + pdMS_TO_TICKS(BRAKE_MS);
        }
        if (BRAKE_MS > 0 && brakeDir != 0 && (int32_t)(xTaskGetTickCount() - brakeUntil) < 0) {
          steer(brakeDir);
          action = "STRAIGHT_BRAKE";
        } else {
          steer(0); // Straight
          action = "STRAIGHT";
        }
        slideDir = 0;
        lastSteer = 0;
        zeroSince = 0;
        lastReported = EV_NONE;
        break;
      case 0b100 :
        steer(-1); // Steer left
        action = "STEER_LEFT";
        lastSteer = -1;
        slideDir = -1;
        lastSide = -1;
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
        else if (lastSteer != 0){
          // Line went past an outer sensor: keep correcting the same way
          action = "000_KEEP_LAST_STEER";
          steer(lastSteer);
          slideDir = lastSteer;
        }
        else if (lastSide != 0){
          // Line left the centre sensor into the gap between sensors (narrow tape).
          // The robot was last correcting towards lastSide and overshot, so the line is now on the
          // other side: correct that way instead of driving straight with the line hidden in the gap.
          action = "000_GAP_SEARCH";
          steer(-lastSide);
          slideDir = -lastSide;
        }
        else{
          // Side unknown (just started, or just resumed after a junction): sweep right, then left,
          // then right again, each sweep wider, until a sensor finds the line or LOST_MS runs out.
          TickType_t inZero = xTaskGetTickCount() - zeroSince;
          int dir = (inZero < pdMS_TO_TICKS(SWEEP_FIRST_MS)) ? sweepFirst
                  : (inZero < pdMS_TO_TICKS(3 * SWEEP_FIRST_MS)) ? -sweepFirst : sweepFirst;
          action = (dir > 0) ? "000_SWEEP_RIGHT" : "000_SWEEP_LEFT";
          steer(dir);
          slideDir = dir;
        }
        break;
      case 0b011 :
        zeroSince = 0;
        // With the narrowed tape, drift no longer reads 011: a 011 held for EVENT_CONFIRM reads is a junction.
        if (ignoreBranches) {
          steer(0); // still crossing the junction we just paused at: go straight
          lastSteer = 0;
          action = "BRANCH_RIGHT_IGNORED";
        }
        else if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_BRANCH_RIGHT){ // print once
            lastReported = EV_BRANCH_RIGHT;
            Serial.printf("event=%s\r\n", eventName(EV_BRANCH_RIGHT));
          }
          if (STOP_ON_EVENT) {
            drive(0,0);
            action = "BRANCH_RIGHT_PAUSE";
            paused = true;
            pauseUntil = xTaskGetTickCount() + pdMS_TO_TICKS(JUNCTION_PAUSE_MS);
            Serial.printf("Junction: pausing %lu ms, then straight.\r\n", (unsigned long)JUNCTION_PAUSE_MS);
          } else {
            steer(1); // 011 is usually drift: correct right (Delivery decides from step 4)
            lastSteer = 1;
            action = "BRANCH_RIGHT_CONTINUE";
          }
        }
        else{
          steer(1); // tape under centre + right: robot is left of the line, correct right
          lastSteer = 1;
          action = "BRANCH_RIGHT_UNCONFIRMED";
        }
        break;
      case 0b110 :
        zeroSince = 0;
        // Same as 011: a 110 held for EVENT_CONFIRM reads is a junction.
        if (ignoreBranches) {
          steer(0); // still crossing the junction we just paused at: go straight
          lastSteer = 0;
          action = "BRANCH_LEFT_IGNORED";
        }
        else if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_BRANCH_LEFT){ // print once
            lastReported = EV_BRANCH_LEFT;
            Serial.printf("event=%s\r\n", eventName(EV_BRANCH_LEFT));
          }
          if (STOP_ON_EVENT) {
            drive(0,0);
            action = "BRANCH_LEFT_PAUSE";
            paused = true;
            pauseUntil = xTaskGetTickCount() + pdMS_TO_TICKS(JUNCTION_PAUSE_MS);
            Serial.printf("Junction: pausing %lu ms, then straight.\r\n", (unsigned long)JUNCTION_PAUSE_MS);
          } else {
            steer(-1); // 110 is usually drift: correct left (Delivery decides from step 4)
            lastSteer = -1;
            action = "BRANCH_LEFT_CONTINUE";
          }
        }
        else{
          steer(-1); // tape under centre + left: robot is right of the line, correct left
          lastSteer = -1;
          action = "BRANCH_LEFT_UNCONFIRMED";
        }
        break;
      case 0b111 :
        zeroSince = 0;
        if (ignoreBranches) {
          steer(0); // still on the junction block we just paused at: go straight
          lastSteer = 0;
          action = "MARK_IGNORED";
        }
        else if (sameCount >= EVENT_CONFIRM){
          if (lastReported != EV_MARK){ // print once
            lastReported = EV_MARK;
            Serial.printf("event=%s\r\n", eventName(EV_MARK));
          }
          if (STOP_ON_MARK) {
            drive(0,0);
            action = "MARK_STOP";
            eventLatched = true;
            Serial.print("Stopped at mark. Press EN (reset) to restart.\r\n");
          }
          else if (STOP_ON_EVENT) {
            // A junction block can also read 111 (all three sensors on it): pause like a junction.
            // Step 4: Delivery uses the event count in the route table to know which event this is.
            drive(0,0);
            action = "MARK_PAUSE";
            paused = true;
            pauseUntil = xTaskGetTickCount() + pdMS_TO_TICKS(JUNCTION_PAUSE_MS);
            Serial.printf("Event: pausing %lu ms, then straight.\r\n", (unsigned long)JUNCTION_PAUSE_MS);
          }
          else {
            steer(0); // keep going: Delivery decides from step 4 on
            action = "MARK_CONTINUE";
          }
        }
        else{
          steer(0);
          action = "MARK_UNCONFIRMED";
        }
        break;
      case 0b101 :
        if (lastPattern != 0b101){ // print once
          Serial.print("Invalid state\r\n");
        }
        // Both outer sensors on black, centre not: only happens on a junction block.
        // Drive straight (keeping the last command could mean staying stopped right after a pause).
        steer(0);
        action = "INVALID_STRAIGHT";
        break;
    }

    // Debug: one line when the pattern or the action changes
    if (DEBUG && (p != lastPattern || strcmp(action, lastAction) != 0)) {
      // Raw pin levels back from the pattern: bit 1 = LINE_LEVEL, bit 0 = the opposite
      int rawL = (p >> 2) & 1;
      int rawC = (p >> 1) & 1;
      int rawR = p & 1;
      Serial.printf("t=%lu raw=%d %d %d p=%d%d%d n=%d -> %s FL=%d FR=%d RL=%d RR=%d\r\n",
                    (unsigned long)xTaskGetTickCount(), rawL, rawC, rawR,
                    (p >> 2) & 1, (p >> 1) & 1, p & 1, sameCount, action, cmdFL, cmdFR, cmdRL, cmdRR);
      lastAction = action;
    }

    lastPattern = p; // remember this read for the next cycle

    vTaskDelayUntil(&lastWake, period);
  }
}