#include "Delivery.h"
#include "Events.h"
#include "Motion.h"
#include "RobotLog.h"
#include <ctype.h>   // toupper

// ---------- Task configuration ----------
const UBaseType_t DELIVERY_PRIORITY = 2;    // below Motion (3) and Safety (4)
const BaseType_t DELIVERY_CORE = 1;
const uint32_t DELIVERY_STACK = 4096;
TaskHandle_t deliveryTaskHandle;

const uint8_t DELIVERY_CMD_QUEUE_LEN = 16;
const uint32_t DELIVERY_WAIT_MS = 20;       // wait this long for a Motion event, then check commands

QueueHandle_t deliveryCmdQueue = NULL;

// ---------- Route tables (count-based: event 1, 2, 3...; the side of a junction is not trusted) ----------
// Routes (from the station): Room A: J1 right, then mark A.
//                            Room B: J1 straight, J2 left, then mark B.
//                            Room C: J1 straight, J2 straight, corner right, then mark C.
static const MotionCmdType ROUTE_A[] = {MC_TURN_RIGHT, MC_STOP};
static const MotionCmdType ROUTE_B[] = {MC_STRAIGHT, MC_TURN_LEFT, MC_STOP};
static const MotionCmdType ROUTE_C[] = {MC_STRAIGHT, MC_STRAIGHT, MC_TURN_RIGHT, MC_STOP};
static const MotionCmdType ROUTE_TEST[] = {MC_STOP};   // single tests: stop at the next event

// ---------- Delivery state (only the Delivery task writes it) ----------
enum DeliveryState : uint8_t { DS_IDLE, DS_DELIVERING, DS_AT_ROOM, DS_TEST, DS_MANUAL };

static const char *dsName(DeliveryState s) {
  switch (s) {
    case DS_IDLE:       return "IDLE";
    case DS_DELIVERING: return "DELIVERING";
    case DS_AT_ROOM:    return "AT_ROOM";
    case DS_TEST:       return "TEST";
    default:            return "MANUAL";
  }
}

static DeliveryState dstate = DS_IDLE;
static char room = 0;                       // room of the current run, 0 = none
static const MotionCmdType *route = ROUTE_TEST;
static uint8_t routeLen = 1;
static uint8_t eventIndex = 0;              // events counted so far on this run
static bool locked = true;                  // SIMULATED (no latch yet: step 6)
static bool item = false;                   // SIMULATED (no item sensor yet: step 6)
static bool paused = false;                 // website stop
static bool fault = false;                  // line lost / turn failed

// Status snapshot for the web task, behind a mutex
static DeliveryStatus status;
static SemaphoreHandle_t statusMutex = NULL;

static const char *cmdName(MotionCmdType t) {
  switch (t) {
    case MC_STOP:       return "STOP";
    case MC_FOLLOW:     return "FOLLOW";
    case MC_STRAIGHT:   return "STRAIGHT";
    case MC_TURN_RIGHT: return "RIGHT";
    case MC_TURN_LEFT:  return "LEFT";
    case MC_UTURN:      return "UTURN";
    case MC_PAUSE:      return "PAUSE";
    case MC_RESUME:     return "RESUME";
    case MC_MANUAL:     return "MANUAL";
    default:            return "WHEEL_TEST";
  }
}

static bool isIdle() {
  return !paused && !fault && (dstate == DS_IDLE || dstate == DS_MANUAL);
}

// Copy the current state into the snapshot the web task reads
static void publish() {
  DeliveryStatus s;
  if (paused || fault)          s.webState = "FAULT";
  else if (dstate == DS_AT_ROOM) s.webState = "ARRIVED";
  else if (dstate == DS_DELIVERING || dstate == DS_TEST) s.webState = "DELIVERING";
  else                          s.webState = "IDLE";
  s.detail = dsName(dstate);
  s.room = (dstate == DS_DELIVERING || dstate == DS_AT_ROOM) ? room : 0;
  s.lastJunction = (dstate == DS_DELIVERING) ? min((int)eventIndex, 2) : 0;
  s.locked = locked;
  s.item = item;
  s.paused = paused;
  s.fault = fault;
  s.idle = isIdle();
  s.manual = (dstate == DS_MANUAL);
  s.eventIndex = eventIndex;
  s.routeLen = routeLen;
  xSemaphoreTake(statusMutex, portMAX_DELAY);
  status = s;
  xSemaphoreGive(statusMutex);
}

void deliveryGetStatus(DeliveryStatus *out) {
  xSemaphoreTake(statusMutex, portMAX_DELAY);
  *out = status;
  xSemaphoreGive(statusMutex);
}

bool deliveryBegin() {
  deliveryCmdQueue = xQueueCreate(DELIVERY_CMD_QUEUE_LEN, sizeof(DeliveryCmd));
  statusMutex = xSemaphoreCreateMutex();
  if (deliveryCmdQueue == NULL || statusMutex == NULL) return false;
  publish();
  return true;
}

bool deliveryPost(char c) {
  DeliveryCmd cmd = {(char)toupper(c)};
  return deliveryCmdQueue != NULL && xQueueSend(deliveryCmdQueue, &cmd, 0) == pdTRUE;
}

static void sendCmd(MotionCmdType t, uint16_t param) {
  MotionCmd c = {t, param};
  if (xQueueSend(motionCmdQueue, &c, 0) != pdTRUE) {
    logPrintf("WARNING: command %s not sent (command queue full)\r\n", cmdName(t));
  }
}

// A single test (F / R / L / U): stop at the next event
static void startTest(const char *title) {
  logPrintf("=== %s ===\r\n", title);
  route = ROUTE_TEST;
  routeLen = 1;
  eventIndex = 0;
  room = 0;
  paused = false;
  fault = false;
  dstate = DS_TEST;
}

// Stop everything and go back to IDLE (the item flag is kept: the website marks the trip Failed if it is set)
static void stopAll() {
  sendCmd(MC_STOP, 0);
  paused = false;
  fault = false;
  dstate = DS_IDLE;
}

// ---------- Commands ----------
static void handleCommand(char c) {
  switch (c) {
    case 'A': case 'B': case 'C':            // dispatch (the website checks the robot is idle first)
      if (!isIdle()) {
        logPrintf("Dispatch to %c ignored: robot busy (%s)\r\n", c, dsName(dstate));
        break;
      }
      room = c;
      if (c == 'A')      { route = ROUTE_A; routeLen = sizeof(ROUTE_A) / sizeof(ROUTE_A[0]); }
      else if (c == 'B') { route = ROUTE_B; routeLen = sizeof(ROUTE_B) / sizeof(ROUTE_B[0]); }
      else               { route = ROUTE_C; routeLen = sizeof(ROUTE_C) / sizeof(ROUTE_C[0]); }
      eventIndex = 0;
      paused = false;
      fault = false;
      locked = true;                         // simulated: door closed and locked for the trip
      item = true;                           // simulated: item loaded
      dstate = DS_DELIVERING;
      logPrintf("=== Run to room %c: %d events ===\r\n", room, routeLen);
      sendCmd(MC_FOLLOW, START_IGNORE_MS);   // leaving the station mark
      webEvent("Departed for room %c", room);
      break;

    case 'F':
      startTest("Line follow test: stops at the first junction/mark");
      sendCmd(MC_FOLLOW, START_IGNORE_MS);
      break;
    case 'R': case 'L':
      startTest("Single turn test");
      sendCmd(c == 'R' ? MC_TURN_RIGHT : MC_TURN_LEFT, 0);
      break;
    case 'U':
      startTest("Single U-turn test");
      sendCmd(MC_UTURN, 0);
      break;
    case 'W':
      stopAll();
      sendCmd(MC_WHEEL_TEST, 0);
      break;
    case 'D':
      DEBUG = !DEBUG;
      logPrintf("Debug log %s\r\n", DEBUG ? "ON" : "OFF");
      break;

    case 'X':                                // stop button
      stopAll();
      logPrint("Stopped (X).\r\n");
      break;

    case 'H':                                // robot carried back to the station (no return trip)
      stopAll();
      room = 0;
      webEvent("Back at station");
      break;

    case 'P':                                // website "stop": hold here; Resume continues the same run
      if (!paused) {
        paused = true;
        sendCmd(MC_PAUSE, 0);
        webEvent("Stopped by administrator");
      }
      break;

    case 'Q':                                // website "resume"
      if (paused) {
        paused = false;
        sendCmd(MC_RESUME, 0);
        webEvent("Resumed by administrator");
      } else if (fault) {                    // robot put back on the line by hand: follow on from here
        fault = false;
        sendCmd(MC_FOLLOW, JUNCTION_IGNORE_MS);
        webEvent("Resumed after fault (event count kept: %d)", eventIndex);
      }
      break;

    case 'K':                                // website "cancel"
      if (dstate == DS_IDLE) {
        locked = true;
        webEvent("Dispatch cancelled");
      } else if (dstate == DS_DELIVERING) {  // no return trip: stop where it is
        stopAll();
        webEvent("Delivery cancelled: robot stopped (bring it back with the joystick)");
      } else if (dstate == DS_TEST || dstate == DS_MANUAL) {
        stopAll();
      }
      break;

    case 'O':                                // website "unlock" (simulated)
      if (isIdle()) {
        locked = false;
        webEvent("Compartment unlocked");
      }
      break;

    case 'M':                                // joystick moved: manual drive (takes over from a run)
      if (dstate != DS_MANUAL) {
        paused = false;
        fault = false;
        dstate = DS_MANUAL;
        sendCmd(MC_MANUAL, 0);
      }
      break;

    default:
      break;                                 // Enter, newline, unknown letters
  }
}

// ---------- Events from Motion ----------
static void handleEvent(LineEvent ev) {
  if (ev == EV_PATH_BLOCKED) {
    // FR-22: the return to station is future work (Dec 11), so the robot keeps waiting. Not a route event.
    webAlert("PATH_BLOCKED", "Obstacle ahead for 30 s. The robot is waiting for the path to clear.");
    return;
  }
  if (ev == EV_LINE_LOST || ev == EV_TURN_FAILED) {
    fault = true;
    webAlert(ev == EV_LINE_LOST ? "LINE_LOST" : "TURN_FAILED",
             "Robot stopped. Put it back on the line, then Resume.");
    return;
  }
  if (dstate != DS_DELIVERING && dstate != DS_TEST) {   // e.g. an event that arrived just after X
    sendCmd(MC_STOP, 0);
    return;
  }
  eventIndex++;
  MotionCmdType next = (eventIndex <= routeLen) ? route[eventIndex - 1] : MC_STOP;
  logPrintf("Event %d: %s -> %s\r\n", eventIndex, eventName(ev), cmdName(next));
  sendCmd(next, 0);

  if (dstate == DS_DELIVERING) {
    if (next != MC_STOP) {
      webEvent("Junction %d: %s", eventIndex, cmdName(next));
    } else {
      dstate = DS_AT_ROOM;
      webEvent("Arrived at room %c", room);
      item = false;                          // simulated: no PIN keypad yet (step 6)
      webEvent("Delivery successful, room %c (simulated, no PIN)", room);
      logPrintf("ARRIVED at room %c. Measure: sensor bar vs mark centre (NFR-10: within 5 cm). "
                "Carry the robot back, then press 'At station'.\r\n", room);
    }
  } else if (next == MC_STOP) {              // test finished
    dstate = DS_IDLE;
    logPrint("Test done: stopped at the event.\r\n");
  }
}

// ---------- Delivery task (aperiodic) ----------
void deliveryTask(void *param) {
  (void) param;
  while (1) {
    // Sleep until Motion reports an event (or DELIVERY_WAIT_MS passes, to check for commands)
    LineEvent ev;
    if (xQueueReceive(motionEventQueue, &ev, pdMS_TO_TICKS(DELIVERY_WAIT_MS)) == pdTRUE) {
      handleEvent(ev);
      publish();
    }
    // Commands from the website / test page
    DeliveryCmd c;
    while (xQueueReceive(deliveryCmdQueue, &c, 0) == pdTRUE) {
      logPrintf("[cmd] %c\r\n", c.c);
      handleCommand(c.c);
      publish();
    }
    // Serial Monitor still works as a backup (same letters)
    while (Serial.available()) {
      char s = (char)toupper(Serial.read());
      if (s > ' ') {
        logPrintf("[serial] %c\r\n", s);
        handleCommand(s);
        publish();
      }
    }
  }
}
