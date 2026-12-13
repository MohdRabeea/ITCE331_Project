#pragma once
#include <Arduino.h>

// =====================================================================
// RobotLog: everything printed goes to USB Serial AND to a ring buffer that the website's test page reads
// (GET /log), so the robot can be debugged over Wi-Fi without a cable (same as the Final sketch).
// Also holds the website's event and alert lists, which GET /status hands over to the website's bridge.
// Used by every task, so each buffer is protected by a mutex.
// =====================================================================

const size_t LOG_BUF_BYTES = 32768;   // Dec 11: 12288 was too small (runs got overwritten)
const int WEB_EVENTS = 16;            // events waiting for the bridge (oldest dropped when full)
const int WEB_ALERTS = 8;             // alerts waiting for the bridge

// Create the mutexes. Call first in setup(), before anything is printed with logPrint/logPrintf.
void logBegin();

// Print to Serial + the web log
void logPrint(const char *s);
void logPrintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Website event log (bridge -> event_log table) and alerts page (bridge -> alerts table).
// Both are also printed to the log.
void webEvent(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void webAlert(const char *code, const char *detail);

// For the web server (Comm module) only:
// Copies the log from byte `since` (all of it if since is too old) into out (size LOG_BUF_BYTES + 1,
// zero-terminated). Returns the head position to ask for next time; *lost = bytes already overwritten.
uint32_t logCopySince(uint32_t since, bool incremental, char *out, uint32_t *lost);

// Copies the waiting events and alerts. take = true removes them (the bridge gets each one once).
struct WebLists {
  char events[WEB_EVENTS][80];
  int eventCount;
  char alertCodes[WEB_ALERTS][24];
  char alertDetails[WEB_ALERTS][80];
  int alertCount;
};
void webListsCopy(WebLists *out, bool take);
