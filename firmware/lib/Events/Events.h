#pragma once
#include <Arduino.h>

// Events: what Motion reports to Delivery when the line pattern changes meaning.

// ---------- Events Motion reports to Delivery (motionEventQueue, see Motion.h) ----------
enum LineEvent : uint8_t { // : uint8_t makes each event 1 byte
  EV_NONE = 0,
  EV_BRANCH_RIGHT = 1,  // 011: right branch or right-hand corner
  EV_BRANCH_LEFT = 2,   // 110: left branch
  EV_MARK = 3,          // 111: room / station mark (or a T met from its stem on the way back)
  EV_LINE_LOST = 4,     // 000 for longer than LOST_MS (also: line not found again after a turn)
  EV_TURN_FAILED = 5,   // a turn rotated TURN_TIMEOUT_MS (U-turn: UTURN_TIMEOUT_MS) without finding the line
  EV_PATH_BLOCKED = 6,  // stopped for an obstacle for BLOCKED_MS (FR-22); Motion keeps waiting for it to clear
};

// Event name for Serial prints.
const char *eventName(LineEvent e);
