#include "Delivery.h"
#include <Wire.h>
#include <ctype.h>     // toupper, isdigit
#include <string.h>
#include "Events.h"
#include "Motion.h"
#include "RobotLog.h"
#include "Compartment.h"   // Compartment class: keypad (PCF8574), LCD, latch servo
#include "Buzzer.h"        // Buzzer class: active buzzer patterns

// Delivery state machine, route table and compartment flow (see Delivery.h for the states and commands).

// ---------- Pins (compartment PCB) ----------
const uint8_t I2C_SDA_PIN = 21;
const uint8_t I2C_SCL_PIN = 22;
const uint8_t LATCH_SERVO_PIN = 32;    // moved from 23 (Dec 12)
const uint8_t ROBOT_BUZZER_PIN = 25;   // HIGH = on

// ---------- Timeouts (NFR-05), checked as tick-count deadlines ----------
const uint32_t LOADING_RELOCK_MS = 60000;
const uint32_t PIN_TIMEOUT_MS = (uint32_t)COMP_RESPONSE_SECONDS * 1000UL;  // 120 s, same as the LCD countdown
const uint32_t COLLECT_TIMEOUT_MS = 120000;

// ---------- Demo PIN (Dec 13) ----------
// Every dispatch (website, test page or Serial) uses this receiver PIN, so the keypad step always runs.
// "" = use the PIN sent with the dispatch instead (the website's per-receiver PIN; none from Serial).
static const char DEMO_PIN[] = "1234";

// ---------- Task configuration ----------
const UBaseType_t DELIVERY_PRIORITY = 2;    // below Motion (3) and Safety (4)
const BaseType_t DELIVERY_CORE = 1;
const uint32_t DELIVERY_STACK = 4096;
TaskHandle_t deliveryTaskHandle;

const uint8_t DELIVERY_CMD_QUEUE_LEN = 16;
const uint32_t DELIVERY_WAIT_MS = 20;       // longest sleep: keypad scan (20 ms debounce) and deadline checks

QueueHandle_t deliveryCmdQueue = NULL;

// ---------- Compartment (Compartment and Buzzer classes) ----------
static Compartment comp;
static Buzzer buzzer;
static SemaphoreHandle_t i2cMutex = NULL;   // ONE mutex for the whole I2C bus (LCD + keypad)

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
enum RoomPhase : uint8_t { RP_WAIT_PIN, RP_COLLECT, RP_DONE, RP_FAILED };

static const char *dsName(DeliveryState s) {
  switch (s) {
    case DS_IDLE:       return "IDLE";
    case DS_DELIVERING: return "DELIVERING";
    case DS_AT_ROOM:    return "AT_ROOM";
    case DS_TEST:       return "TEST";
    default:            return "MANUAL";
  }
}

static const char *rpName(RoomPhase p) {
  switch (p) {
    case RP_WAIT_PIN: return "AT_ROOM/WAIT_PIN";
    case RP_COLLECT:  return "AT_ROOM/COLLECT";
    case RP_DONE:     return "AT_ROOM/DELIVERED";
    default:          return "AT_ROOM/FAILED";
  }
}

static DeliveryState dstate = DS_IDLE;
static RoomPhase phase = RP_DONE;           // only meaningful in DS_AT_ROOM
static char room = 0;                       // room of the current run, 0 = none
static char pin[5] = "";                    // receiver's PIN for this run, "" = no keypad step
static const MotionCmdType *route = ROUTE_TEST;
static uint8_t routeLen = 1;
static uint8_t eventIndex = 0;              // events counted so far on this run
static bool locked = true;                  // latch servo position
static bool item = false;                   // set at dispatch, cleared on collection (no item sensor)
static bool paused = false;                 // website stop
static bool fault = false;                  // line lost / turn failed

// Deadlines (tick counts). 0 = not running.
static TickType_t loadingUntil = 0;         // unlocked at the station: re-lock at this time
static TickType_t pinUntil = 0;             // WAIT_PIN: receiver must answer by then
static TickType_t collectUntil = 0;         // COLLECT: auto-lock at this time
static TickType_t readyAt = 0;              // show "Ready" on the LCD at this time (after a short message)
static int lastWrong = 0;                   // wrong PINs already reported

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

static TickType_t now() { return xTaskGetTickCount(); }
static TickType_t after(uint32_t ms) {          // deadline ms from now (never 0, which means "off")
  TickType_t t = now() + pdMS_TO_TICKS(ms);
  return t ? t : 1;
}
static bool due(TickType_t deadline) { return deadline && (int32_t)(now() - deadline) >= 0; }

static bool isIdle() {
  return !paused && !fault && (dstate == DS_IDLE || dstate == DS_MANUAL);
}

// The robot is standing still: the compartment may be opened (NFR-08: never open while moving)
static bool canUnlock() {
  return dstate == DS_IDLE || dstate == DS_AT_ROOM || paused || fault;
}

// ---------- Compartment helpers ----------
static void latchLock() {
  comp.lock();
  locked = true;
}

static void latchUnlock() {
  comp.unlock();
  locked = false;
}

static void lcd(const char *l1, const char *l2) {
  comp.showMessage(l1, l2);
}

static void showReadySoon(uint32_t ms) {        // short message now, "Ready" afterwards (at the station)
  readyAt = after(ms);
}

// Copy the current state into the snapshot the web task reads
static void publish() {
  DeliveryStatus s;
  if (paused || fault)          s.webState = "FAULT";
  else if (dstate == DS_AT_ROOM) s.webState = "ARRIVED";
  else if (dstate == DS_DELIVERING || dstate == DS_TEST) s.webState = "DELIVERING";
  else                          s.webState = "IDLE";
  s.detail = (dstate == DS_AT_ROOM) ? rpName(phase) : dsName(dstate);
  s.room = (dstate == DS_DELIVERING || dstate == DS_AT_ROOM) ? room : 0;
  s.lastJunction = (dstate == DS_DELIVERING) ? min((int)eventIndex, 2) : 0;
  s.locked = locked;
  s.item = item;
  s.paused = paused;
  s.fault = fault;
  s.idle = isIdle();
  s.canUnlock = canUnlock();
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

// Print every device on the I2C bus (expected: keypad PCF8574 0x20, LCD backpack 0x27 or 0x3F)
static void i2cScan() {
  char line[96] = "I2C devices:";
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      size_t n = strlen(line);
      snprintf(line + n, sizeof(line) - n, " 0x%02X", a);
      found++;
    }
  }
  logPrintf("%s%s\r\n", line, found ? "" : " none (check SDA/SCL/3.3V/GND)");
}

bool deliveryBegin() {
  deliveryCmdQueue = xQueueCreate(DELIVERY_CMD_QUEUE_LEN, sizeof(DeliveryCmd));
  statusMutex = xSemaphoreCreateMutex();
  i2cMutex = xSemaphoreCreateMutex();
  if (deliveryCmdQueue == NULL || statusMutex == NULL || i2cMutex == NULL) return false;

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);   // the I2C bus is started once, here (never inside the classes)
  i2cScan();
  comp.begin(Wire, i2cMutex, LATCH_SERVO_PIN);   // servo attached and locked, keypad released, LCD init
  locked = true;
  buzzer.begin(ROBOT_BUZZER_PIN);
  logPrintf("Compartment: keypad PCF8574 0x%02X, LCD 0x%02X, latch servo GPIO %d (LEDC channel %d), buzzer GPIO %d\r\n",
            COMP_KEYPAD_ADDR, comp.lcdAddress(), LATCH_SERVO_PIN, COMP_SERVO_CHANNEL, ROBOT_BUZZER_PIN);
  lcd("Ready", "");
  buzzer.beep(1, 100, 0);                 // one short beep = booted OK
  publish();
  return true;
}

bool deliveryPost(char c, const char *p) {
  DeliveryCmd cmd;
  cmd.c = (char)toupper(c);
  cmd.pin[0] = 0;
  if (p) {
    strncpy(cmd.pin, p, sizeof(cmd.pin) - 1);
    cmd.pin[sizeof(cmd.pin) - 1] = 0;
  }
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
  latchLock();                              // never move unlocked (NFR-08)
  loadingUntil = 0;
  dstate = DS_TEST;
  lcd("Test run", "");
}

// Stop everything and go back to IDLE (the item flag is kept: the website marks the trip Failed if it is set)
static void stopAll() {
  sendCmd(MC_STOP, 0);
  paused = false;
  fault = false;
  dstate = DS_IDLE;
}

// Leave the room phase: keypad disarmed, latch locked, room timers off
static void endRoom() {
  comp.setExpectedPin("");
  latchLock();
  pinUntil = 0;
  collectUntil = 0;
}

// ---------- At the room ----------
static void arriveAtRoom() {
  dstate = DS_AT_ROOM;
  webEvent("Arrived at room %c", room);
  buzzer.beep(3, 200, 200);                 // FR-23: arrival notification
  if (pin[0]) {
    phase = RP_WAIT_PIN;
    lastWrong = 0;
    comp.setExpectedPin(pin);               // keypad armed: the LCD shows "Enter PIN", tries and time left
    pinUntil = after(PIN_TIMEOUT_MS);
    logPrintf("ARRIVED at room %c: waiting for the receiver's PIN (%lu s)\r\n",
              room, (unsigned long)(PIN_TIMEOUT_MS / 1000));
  } else {                                  // no PIN (Serial / test page): no keypad step
    phase = RP_DONE;
    item = false;
    lcd("Arrived", "(no PIN set)");
    webEvent("Delivery successful, room %c (no PIN)", room);
  }
  logPrintf("Measure: sensor bar vs mark centre (NFR-10: within 5 cm). Afterwards carry the robot back "
            "and press 'At station'.\r\n");
}

static void startCollect(const char *how) {
  phase = RP_COLLECT;
  pinUntil = 0;
  latchUnlock();
  comp.hashPressed();                       // forget any earlier '#'
  collectUntil = after(COLLECT_TIMEOUT_MS);
  lcd("Collect item", "Press # when done");
  webEvent("%s: compartment unlocked at room %c", how, room);
}

static void finishCollect(bool timedOut) {
  phase = RP_DONE;
  collectUntil = 0;
  latchLock();
  item = false;
  lcd("Delivered", "Thank you!");
  buzzer.beep(1, 80, 0);
  webEvent("Delivery successful, room %c%s", room, timedOut ? " (locked after 2 min)" : "");
}

static void failRoom(const char *code, const char *detail, const char *l1, const char *l2) {
  phase = RP_FAILED;
  endRoom();                                // item stays locked inside
  lcd(l1, l2);
  webAlert(code, detail);
}

// Called on every wake while AT_ROOM: keypad results and the 2 min deadlines
static void roomTick() {
  if (phase == RP_WAIT_PIN) {
    int w = comp.wrongAttempts();
    if (w != lastWrong) {                   // a new wrong PIN
      lastWrong = w;
      logPrintf("Wrong PIN at room %c (%d/%d)\r\n", room, w, COMP_MAX_ATTEMPTS);
      if (w < COMP_MAX_ATTEMPTS) buzzer.beep(1, 400, 0);
    }
    if (comp.pinAccepted()) {               // correct PIN: unlock within 1 s (NFR-06)
      buzzer.beep(1, 80, 0);
      startCollect("PIN accepted");
    } else if (w >= COMP_MAX_ATTEMPTS) {    // FR-25
      buzzer.beep(5, 150, 100);
      char d[64];
      snprintf(d, sizeof(d), "3 wrong PIN entries at room %c. Item kept locked.", room);
      failRoom("WRONG_PIN", d, "Wrong PIN", "No tries left");
    } else if (due(pinUntil)) {             // FR-29
      buzzer.beep(2, 300, 200);
      char d[64];
      snprintf(d, sizeof(d), "No PIN within 2 min at room %c. Item kept locked.", room);
      failRoom("NO_RESPONSE", d, "Time expired", "Item kept locked");
    }
  } else if (phase == RP_COLLECT) {
    if (comp.hashPressed()) finishCollect(false);     // receiver confirms: item taken, door closed
    else if (due(collectUntil)) finishCollect(true);  // FR-26 collection time
  }
}

// ---------- Commands ----------
static void handleCommand(const DeliveryCmd &cmd) {
  char c = cmd.c;
  switch (c) {
    case 'A': case 'B': case 'C':            // dispatch (the website checks the robot is idle first)
      if (!isIdle()) {
        logPrintf("Dispatch to %c ignored: robot busy (%s)\r\n", c, dsName(dstate));
        break;
      }
      room = c;
      strncpy(pin, DEMO_PIN[0] ? DEMO_PIN : cmd.pin, sizeof(pin) - 1);   // demo: always 1234
      pin[sizeof(pin) - 1] = 0;
      if (c == 'A')      { route = ROUTE_A; routeLen = sizeof(ROUTE_A) / sizeof(ROUTE_A[0]); }
      else if (c == 'B') { route = ROUTE_B; routeLen = sizeof(ROUTE_B) / sizeof(ROUTE_B[0]); }
      else               { route = ROUTE_C; routeLen = sizeof(ROUTE_C) / sizeof(ROUTE_C[0]); }
      eventIndex = 0;
      paused = false;
      fault = false;
      latchLock();                           // FR-11 / NFR-08: locked before the robot moves
      loadingUntil = 0;
      readyAt = 0;
      item = true;                           // no item sensor: dispatch means the item is inside
      dstate = DS_DELIVERING;
      logPrintf("=== Run to room %c: %d events, PIN %s ===\r\n", room, routeLen, pin[0] ? "set" : "none");
      {
        char l2[17];
        snprintf(l2, sizeof(l2), "to room %c", room);
        lcd("Delivering", l2);
      }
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
      endRoom();
      room = 0;
      pin[0] = 0;
      loadingUntil = 0;
      lcd("Ready", "");
      webEvent("Back at station");
      break;

    case 'P':                                // website "stop": hold here; Resume continues the same run
      if (!paused) {
        paused = true;
        sendCmd(MC_PAUSE, 0);
        webEvent("Stopped by administrator");
        if (dstate != DS_AT_ROOM) lcd("Stopped", "by administrator");  // at the room: keep the PIN screen
      }
      break;

    case 'Q':                                // website "resume"
      if (paused || fault) {
        if (!locked && dstate != DS_AT_ROOM && dstate != DS_IDLE) {
          latchLock();                       // NFR-08: lock before moving again (after an override unlock)
          webEvent("Compartment locked before resuming");
        }
      }
      if (paused) {
        paused = false;
        sendCmd(MC_RESUME, 0);
        webEvent("Resumed by administrator");
        if (dstate == DS_DELIVERING) lcd("Delivering", "");
      } else if (fault) {                    // robot put back on the line by hand: follow on from here
        fault = false;
        sendCmd(MC_FOLLOW, JUNCTION_IGNORE_MS);
        webEvent("Resumed after fault (event count kept: %d)", eventIndex);
        if (dstate == DS_DELIVERING) lcd("Delivering", "");
      }
      break;

    case 'K':                                // website "cancel"
      if (dstate == DS_IDLE) {
        latchLock();
        loadingUntil = 0;
        lcd("Dispatch", "cancelled");
        showReadySoon(2000);
        webEvent("Dispatch cancelled");
      } else if (dstate == DS_DELIVERING) {  // no return trip: stop where it is
        stopAll();
        lcd("Delivery", "cancelled");
        webEvent("Delivery cancelled: robot stopped (bring it back with the joystick)");
      } else if (dstate == DS_AT_ROOM) {     // stays at the room until "At station"
        if (phase == RP_WAIT_PIN || phase == RP_COLLECT) {
          phase = RP_FAILED;
          endRoom();
        }
        lcd("Delivery", "cancelled");
        webEvent("Delivery cancelled at room %c", room);
      } else if (dstate == DS_TEST || dstate == DS_MANUAL) {
        stopAll();
      }
      break;

    case 'O':                                // website "unlock"
      if (!canUnlock()) {
        logPrint("Unlock refused: robot is moving (NFR-08)\r\n");
      } else if (dstate == DS_IDLE && !paused && !fault) {   // loading (or retrieval) at the station
        latchUnlock();
        item = false;                        // no item sensor: an unlock at the station empties / reloads it
        loadingUntil = after(LOADING_RELOCK_MS);
        readyAt = 0;
        lcd("Load item", "Locks in 60 s");
        webEvent("Compartment unlocked");
      } else if (dstate == DS_AT_ROOM) {     // administrator override at the room (FR-33)
        comp.setExpectedPin("");
        startCollect("Administrator override");
      } else {                               // stopped mid-route (paused / fault): override, locked on Resume
        latchUnlock();
        lcd("Unlocked by", "administrator");
        webEvent("Compartment unlocked by administrator (override)");
      }
      break;

    case 'M':                                // joystick moved: manual drive (takes over from a run)
      if (dstate != DS_MANUAL) {
        if (dstate == DS_AT_ROOM) endRoom();
        paused = false;
        fault = false;
        latchLock();                         // never move unlocked (NFR-08)
        loadingUntil = 0;
        dstate = DS_MANUAL;
        sendCmd(MC_MANUAL, 0);
        lcd("Manual drive", "");
      }
      break;

    default:
      break;                                 // Enter, newline, unknown letters
  }
}

// ---------- Events from Motion ----------
static void handleEvent(LineEvent ev) {
  if (ev == EV_PATH_BLOCKED) {
    // FR-22: the return to station is future work, so the robot keeps waiting. Not a route event.
    webAlert("PATH_BLOCKED", "Obstacle ahead for 30 s. The robot is waiting for the path to clear.");
    lcd("Path blocked", "Please clear");
    return;
  }
  if (ev == EV_LINE_LOST || ev == EV_TURN_FAILED) {
    fault = true;
    webAlert(ev == EV_LINE_LOST ? "LINE_LOST" : "TURN_FAILED",
             "Robot stopped. Put it back on the line, then Resume.");
    lcd(ev == EV_LINE_LOST ? "Line lost" : "Turn failed", "Waiting for staff");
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
      arriveAtRoom();
    }
  } else if (next == MC_STOP) {              // test finished
    dstate = DS_IDLE;
    lcd("Ready", "");
    logPrint("Test done: stopped at the event.\r\n");
  }
}

// ---------- Deadlines that are not tied to the room ----------
static void stationTick() {
  if (due(loadingUntil)) {                   // unlocked at the station, no dispatch within 60 s
    loadingUntil = 0;
    if (dstate == DS_IDLE && !locked) {
      latchLock();
      lcd("Ready", "");
      webEvent("Compartment re-locked (no dispatch within 60 s)");
    }
  }
  if (due(readyAt)) {
    readyAt = 0;
    if (dstate == DS_IDLE) lcd("Ready", "");
  }
}

// ---------- Delivery task (aperiodic) ----------
void deliveryTask(void *param) {
  (void) param;
  while (1) {
    // Sleep until Motion reports an event (or DELIVERY_WAIT_MS passes: keypad scan, deadlines, commands)
    LineEvent ev;
    if (xQueueReceive(motionEventQueue, &ev, pdMS_TO_TICKS(DELIVERY_WAIT_MS)) == pdTRUE) {
      handleEvent(ev);
    }
    // Commands from the website / test page
    DeliveryCmd c;
    while (xQueueReceive(deliveryCmdQueue, &c, 0) == pdTRUE) {
      logPrintf("[cmd] %c\r\n", c.c);
      handleCommand(c);
    }
    // Serial Monitor still works as a backup (same letters; a dispatch from Serial has no PIN)
    while (Serial.available()) {
      char s = (char)toupper(Serial.read());
      if (s > ' ') {
        logPrintf("[serial] %c\r\n", s);
        DeliveryCmd sc;
        sc.c = s;
        sc.pin[0] = 0;
        handleCommand(sc);
      }
    }
    // Compartment: keypad scan + LCD refresh (I2C, behind i2cMutex), buzzer patterns, deadlines
    comp.update();
    buzzer.update();
    if (dstate == DS_AT_ROOM) roomTick();
    stationTick();
    publish();
  }
}
