#pragma once
#include <Arduino.h>

// ---------- Events Motion reports (to Delivery from step 4 on; printed for now) ----------
enum LineEvent : uint8_t { // : uint8_t makes each event 1 byte
  EV_NONE = 0,
  EV_BRANCH_RIGHT = 1,  // 011: right branch or right-hand corner
  EV_BRANCH_LEFT = 2,   // 110: left branch
  EV_MARK = 3,          // 111: room / station mark (or a T met from its stem on the way back)
  EV_LINE_LOST = 4,     // 000 for longer than LOST_MS
};

// Event name for Serial prints.
const char *eventName(LineEvent e);
