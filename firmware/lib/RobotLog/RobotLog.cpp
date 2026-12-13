#include "RobotLog.h"
#include <stdarg.h>
#include <string.h>

// Serial + web log ring buffer, and the website's event/alert lists (see RobotLog.h).

// Log ring buffer: logHead counts every byte ever written; byte i lives at logBuf[i % LOG_BUF_BYTES].
static char logBuf[LOG_BUF_BYTES];
static uint32_t logHead = 0;
static SemaphoreHandle_t logMutex = NULL;

// Website events / alerts, taken by GET /status
static WebLists lists;
static SemaphoreHandle_t listMutex = NULL;

void logBegin() {
  logMutex = xSemaphoreCreateMutex();
  listMutex = xSemaphoreCreateMutex();
  lists.eventCount = 0;
  lists.alertCount = 0;
}

static void logWrite(const char *s, size_t n) {
  Serial.write((const uint8_t *)s, n);
  if (logMutex == NULL) return;   // before logBegin(): Serial only
  xSemaphoreTake(logMutex, portMAX_DELAY);
  for (size_t i = 0; i < n; i++) {
    logBuf[(logHead + i) % LOG_BUF_BYTES] = s[i];
  }
  logHead += n;
  xSemaphoreGive(logMutex);
}

void logPrint(const char *s) {
  logWrite(s, strlen(s));
}

void logPrintf(const char *fmt, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  if (n >= (int)sizeof(buf)) n = sizeof(buf) - 1;
  logWrite(buf, (size_t)n);
}

void webEvent(const char *fmt, ...) {
  char buf[80];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  logPrintf("[website event] %s\r\n", buf);
  xSemaphoreTake(listMutex, portMAX_DELAY);
  if (lists.eventCount == WEB_EVENTS) {   // full: drop the oldest
    memmove(lists.events[0], lists.events[1], sizeof(lists.events[0]) * (WEB_EVENTS - 1));
    lists.eventCount--;
  }
  strncpy(lists.events[lists.eventCount], buf, sizeof(lists.events[0]) - 1);
  lists.events[lists.eventCount][sizeof(lists.events[0]) - 1] = 0;
  lists.eventCount++;
  xSemaphoreGive(listMutex);
}

void webAlert(const char *code, const char *detail) {
  logPrintf("[website alert] %s: %s\r\n", code, detail);
  xSemaphoreTake(listMutex, portMAX_DELAY);
  if (lists.alertCount == WEB_ALERTS) {
    memmove(lists.alertCodes[0], lists.alertCodes[1], sizeof(lists.alertCodes[0]) * (WEB_ALERTS - 1));
    memmove(lists.alertDetails[0], lists.alertDetails[1], sizeof(lists.alertDetails[0]) * (WEB_ALERTS - 1));
    lists.alertCount--;
  }
  int i = lists.alertCount;
  strncpy(lists.alertCodes[i], code, sizeof(lists.alertCodes[0]) - 1);
  lists.alertCodes[i][sizeof(lists.alertCodes[0]) - 1] = 0;
  strncpy(lists.alertDetails[i], detail, sizeof(lists.alertDetails[0]) - 1);
  lists.alertDetails[i][sizeof(lists.alertDetails[0]) - 1] = 0;
  lists.alertCount++;
  xSemaphoreGive(listMutex);
}

uint32_t logCopySince(uint32_t since, bool incremental, char *out, uint32_t *lost) {
  xSemaphoreTake(logMutex, portMAX_DELAY);
  uint32_t head = logHead;
  uint32_t oldest = (head > LOG_BUF_BYTES) ? head - LOG_BUF_BYTES : 0;
  uint32_t from = oldest;
  *lost = 0;
  if (incremental) {
    if (since > head) since = oldest;           // robot was reset: send what we have
    if (since < oldest) *lost = oldest - since; // client too slow: part was overwritten
    else from = since;
  }
  uint32_t len = head - from;
  for (uint32_t i = 0; i < len; i++) {
    out[i] = logBuf[(from + i) % LOG_BUF_BYTES];
  }
  xSemaphoreGive(logMutex);
  out[len] = 0;
  return head;
}

void webListsCopy(WebLists *out, bool take) {
  xSemaphoreTake(listMutex, portMAX_DELAY);
  memcpy(out, &lists, sizeof(lists));
  if (take) {
    lists.eventCount = 0;
    lists.alertCount = 0;
  }
  xSemaphoreGive(listMutex);
}
