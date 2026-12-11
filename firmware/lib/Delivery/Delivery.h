#pragma once
#include <Arduino.h>

// =====================================================================
// Delivery (steps 4 + 5): the delivery state machine and the route table.
// Delivery task (aperiodic): wakes on an event from Motion (motionEventQueue) or a command from the
// website / Serial (deliveryCmdQueue). For each event it counts it, looks up the route table and sends
// Motion the next action (motionCmdQueue). Motion never knows the route.
//
// States: IDLE (at the station) -> DELIVERING (run to a room) -> AT_ROOM (attempt finished, waiting to
// be carried back) -> "At station" -> IDLE. Also TEST (single turn / follow tests) and MANUAL (joystick).
// Dec 11 scope: no return trip (future work); the compartment is SIMULATED like the Final sketch
// (dispatch = item inside + locked, arriving at the room = delivered, no PIN); no heartbeat (FR-38).
//
// Command letters (website / test page / Serial):
//   A B C  run to that room          F  follow only (stop at the first event)
//   R L    turn right / left here    U  U-turn here           W  wheel test      D  debug log on/off
//   P / Q  pause / resume (website stop / resume; Q after a fault: follow on from here)
//   K      cancel                    O  unlock (simulated)    M  manual drive (joystick)
//   H      at station (robot carried back from the room)      X  stop
// =====================================================================

// ---------- Task configuration ----------
extern const UBaseType_t DELIVERY_PRIORITY;  // 2: below Motion (3) and Safety (4)
extern const BaseType_t DELIVERY_CORE;
extern const uint32_t DELIVERY_STACK;
extern TaskHandle_t deliveryTaskHandle;

// Commands from the website / Serial
struct DeliveryCmd {
  char c;      // command letter (see above)
};
extern QueueHandle_t deliveryCmdQueue;

// Snapshot of the robot's status for the website. Delivery writes it, the web task reads it;
// both go through deliveryGetStatus() / the status mutex.
struct DeliveryStatus {
  const char *webState;   // as the website names it: IDLE / DELIVERING / ARRIVED / FAULT
  const char *detail;     // Delivery's own state name
  char room;              // 'A' / 'B' / 'C', or 0 = none
  int lastJunction;       // junctions passed on the way to the room (0..2)
  bool locked;            // SIMULATED
  bool item;              // SIMULATED
  bool paused;            // website stop
  bool fault;             // line lost / turn failed: waiting for Resume
  bool idle;              // ready for dispatch / unlock
  bool manual;            // joystick drive active
  uint8_t eventIndex;     // events counted on this run
  uint8_t routeLen;
};

// Queue + status mutex. Call in setup() before creating any task. Returns false on failure.
bool deliveryBegin();

// Web task / Serial: queue a command letter. Returns false if the queue is full.
bool deliveryPost(char c);

// Web task: copy of the current status
void deliveryGetStatus(DeliveryStatus *out);

// ---------- Task prototype ----------
void deliveryTask(void *param);
