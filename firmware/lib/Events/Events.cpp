#include "Events.h"

// Event name for Serial and web log prints.
const char *eventName(LineEvent e) {
  switch (e) {
    case EV_BRANCH_RIGHT: return "BRANCH_RIGHT";
    case EV_BRANCH_LEFT:  return "BRANCH_LEFT";
    case EV_MARK:         return "MARK";
    case EV_LINE_LOST:    return "LINE_LOST";
    case EV_TURN_FAILED:  return "TURN_FAILED";
    case EV_PATH_BLOCKED: return "PATH_BLOCKED";
    default:              return "NONE";
  }
}
