#pragma once
#include <Arduino.h>

// =====================================================================
// Delivery (steps 4-6): the delivery state machine, the route table and the compartment.
// Delivery task (aperiodic): wakes on an event from Motion (motionEventQueue) or a command from the
// website / Serial (deliveryCmdQueue), at least every DELIVERY_WAIT_MS. For each event it counts it,
// looks up the route table and sends Motion the next action (motionCmdQueue). Motion never knows the route.
// On every wake it also runs Talal's Compartment (keypad + LCD) and Buzzer, and checks its deadlines
// (tick-count timeouts): no separate UI task.
//
// States: IDLE (at the station) -> DELIVERING (run to a room) -> AT_ROOM -> "At station" -> IDLE.
//   AT_ROOM phases: WAIT_PIN (keypad armed, 2 min) -> COLLECT (unlocked; '#' or 2 min -> locked) -> DONE
//                   WAIT_PIN -> FAILED (3 wrong PINs or no PIN in 2 min: item stays locked, alert)
//   Also TEST (single turn / follow tests) and MANUAL (joystick).
// Dec 12 scope: no return trip (future work: the robot is carried back, then "At station"); no door or
// item sensor (the item flag is set at dispatch and cleared on collection); no heartbeat (FR-38).
//
// Command letters (website / test page / Serial):
//   A B C  run to that room (the website also sends the receiver's 4-digit PIN; without a PIN, e.g. from
//          Serial, arriving counts as delivered with no keypad step)
//   F  follow only (stop at the first event)     R L  turn right / left here     U  U-turn here
//   W  wheel test        D  debug log on/off      X  stop        M  manual drive (joystick)
//   P / Q  pause / resume (website stop / resume; Q after a fault: follow on from here)
//   K      cancel        O  unlock (loading at the station, or administrator override while stopped)
//   H      at station (robot carried back from the room)
// =====================================================================

// ---------- Pins (Talal's compartment PCB) ----------
extern const uint8_t I2C_SDA_PIN;       // 21
extern const uint8_t I2C_SCL_PIN;       // 22
extern const uint8_t LATCH_SERVO_PIN;   // 32 (moved from 23, Dec 12)
extern const uint8_t ROBOT_BUZZER_PIN;  // 25

// ---------- Timeouts (NFR-05) ----------
extern const uint32_t LOADING_RELOCK_MS;  // unlocked at the station, no dispatch -> re-lock (60 s, close to FR-09)
extern const uint32_t PIN_TIMEOUT_MS;     // receiver response time (FR-24 / FR-29, 2 min)
extern const uint32_t COLLECT_TIMEOUT_MS; // collection time after the correct PIN (FR-26 / FR-27, 2 min)

// ---------- Task configuration ----------
extern const UBaseType_t DELIVERY_PRIORITY;  // 2: below Motion (3) and Safety (4)
extern const BaseType_t DELIVERY_CORE;
extern const uint32_t DELIVERY_STACK;
extern TaskHandle_t deliveryTaskHandle;

// Commands from the website / Serial
struct DeliveryCmd {
  char c;        // command letter (see above)
  char pin[5];   // dispatch only: receiver's 4-digit PIN, "" = none
};
extern QueueHandle_t deliveryCmdQueue;

// Snapshot of the robot's status for the website. Delivery writes it, the web task reads it;
// both go through deliveryGetStatus() / the status mutex.
struct DeliveryStatus {
  const char *webState;   // as the website names it: IDLE / DELIVERING / ARRIVED / FAULT
  const char *detail;     // Delivery's own state (and AT_ROOM phase) name
  char room;              // 'A' / 'B' / 'C', or 0 = none
  int lastJunction;       // junctions passed on the way to the room (0..2)
  bool locked;            // latch servo position
  bool item;              // set at dispatch, cleared on collection (no item sensor)
  bool paused;            // website stop
  bool fault;             // line lost / turn failed: waiting for Resume
  bool idle;              // ready for dispatch
  bool canUnlock;         // robot standing still: loading unlock or administrator override allowed
  bool manual;            // joystick drive active
  uint8_t eventIndex;     // events counted on this run
  uint8_t routeLen;
};

// I2C bus, compartment (servo, keypad, LCD), buzzer, queue and status mutex.
// Call in setup() BEFORE commBegin() (the servo is attached before Wi-Fi starts, as on Talal's bench)
// and before creating any task. Returns false on failure.
bool deliveryBegin();

// Web task / Serial: queue a command letter (pin only for a dispatch). Returns false if the queue is full.
bool deliveryPost(char c, const char *pin = nullptr);

// Web task: copy of the current status
void deliveryGetStatus(DeliveryStatus *out);

// ---------- Task prototype ----------
void deliveryTask(void *param);
