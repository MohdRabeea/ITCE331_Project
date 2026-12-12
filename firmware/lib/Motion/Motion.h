#pragma once
#include <Arduino.h>
#include "Events.h"

// =====================================================================
// Motion: line following + junction actions (motion of the Final sketch, Dec 11).
// Motion follows the line. On every confirmed event (011 / 110 / 111) it stops, sends the event to
// Delivery (motionEventQueue) and waits for a command (motionCmdQueue): STRAIGHT, TURN_RIGHT,
// TURN_LEFT, UTURN or STOP. It does the action (cross / advance + rotate + acquire), then follows
// the line again by itself until the next event. Line lost or a failed turn: it stops (fault),
// reports EV_LINE_LOST / EV_TURN_FAILED and waits for a command (FOLLOW = carry on from here).
// Motion does not know the route: Delivery counts the events and looks up the route table.
// =====================================================================

// ---------- Commands Delivery sends to Motion (motionCmdQueue) ----------
enum MotionCmdType : uint8_t {
  MC_STOP = 0,        // stop now and stay stopped (also: "this event is the room mark")
  MC_FOLLOW = 1,      // follow the line from here. param = ms to ignore events (leaving the station / a junction)
  MC_STRAIGHT = 2,    // at a junction: drive straight across it, then follow
  MC_TURN_RIGHT = 3,  // at a junction: advance, rotate right, acquire the branch, then follow. param = extra advance ms
  MC_TURN_LEFT = 4,   // same, rotate left
  MC_UTURN = 5,       // on a room mark: rotate ~180 degrees on the spot, acquire, then follow
  MC_WHEEL_TEST = 6,  // diagnostic: each wheel forward 1 s, then reverse 1 s (blocks Motion ~11 s)
  MC_PAUSE = 7,       // website "stop": hold where it is, in any state (timers frozen)
  MC_RESUME = 8,      // website "resume": continue the same state after MC_PAUSE
  MC_MANUAL = 9,      // joystick: drive from the values set with motionSetManual()
};

struct MotionCmd {
  MotionCmdType type;
  uint16_t param;     // see MotionCmdType (0 if unused)
};

// Created by motionBegin() before the tasks start.
extern QueueHandle_t motionCmdQueue;    // Delivery -> Motion: MotionCmd
extern QueueHandle_t motionEventQueue;  // Motion -> Delivery: LineEvent

// Queues + the manual-drive mutex. Call in setup() before creating any task. Returns false on failure.
bool motionBegin();

// Name of Motion's current state (for the status page and the log).
const char *motionStateName();

// ---------- Manual drive (joystick on the robot's test page) ----------
extern const int MANUAL_MAX_PWM;         // cap on each joystick axis
extern const uint32_t MANUAL_TIMEOUT_MS; // no update for this long -> motors stop (Wi-Fi drop safety)
// Web task: store the latest joystick values (forward, slide right, rotate clockwise). Protected by a mutex.
void motionSetManual(int forward, int sideways, int turn);

// ---------- Tuning ----------
extern const int32_t BASE_SPEED;       // 0..255 PWM
extern const uint32_t LOST_MS;         // maximum amount of time a pattern reading of 000 is accepted before it is considered a line loss
extern const uint8_t EVENT_CONFIRM;    // same event pattern on N reads in a row
extern volatile bool DEBUG;            // print a line on every pattern/action/state change (D on the test page toggles it)
extern const uint32_t SWEEP_FIRST_MS;      // 000 with no known side: sweep one way this long, then the other 2x, then back
extern const uint32_t BRAKE_MS;            // counter-slide on reaching the line, 0 = off
extern const uint32_t JUNCTION_IGNORE_MS;  // after a crossing / a fault resume, ignore 011/110/111 this long (still on the junction tape)

// .... CODE BELOW NEEDS REVIEW

// ---------- Drift correction (mecanum strafe + a little rotation) ----------
extern const int32_t STRAFE;           // sideways part (PWM) when correcting drift
extern const int32_t YAW_CORR;         // rotation part (PWM) toward the line when correcting drift, 0 = off
extern const int32_t STRAIGHT_BIAS;    // constant slide (PWM), + = right: cancels the robot's drift

// Drift correction: dir +1 = slide right, -1 = slide left, 0 = straight.
void steer(int dir);

// ---------- Junction actions ----------
extern const uint32_t START_IGNORE_MS;     // Delivery: FOLLOW param when leaving the station mark
extern const uint32_t EVENT_STOP_MS;       // stop at every event at least this long before acting
extern const uint32_t ADVANCE_MS;          // turn: drive forward this long so the robot's centre is over the junction
extern const uint32_t RETURN_ADVANCE_EXTRA_MS; // Delivery: TURN param at the T / corner on the way back
extern const int32_t TURN_SPEED;           // turn: rotation PWM
extern const int32_t TURN_SLOW_SPEED;      // turn: rotation PWM while searching for the line
extern const uint32_t TURN_MIN_MS;         // turn: rotate fast and ignore the sensors this long

// ---------- Stop reasons (step 3: obstacle; step 4: website stop) ----------
// Motion holds the robot stopped while a stop reason holds, and resumes the same state afterwards; the
// timers of that state are shifted by the paused time, so a turn or a crossing continues where it stopped.
//   - obstacle (Safety's flag): only in the states that drive forward (FOLLOW, CROSS, ADVANCE, ACQUIRE).
//     Not while rotating on the spot (ROTATE, TURN_BRAKE, SETTLE): the robot is not moving forward,
//     and the sensor sweeps across walls while it turns.
//   - website stop (MC_PAUSE ... MC_RESUME): in every state.
extern const uint32_t BLOCKED_MS;          // stopped this long -> EV_PATH_BLOCKED to Delivery (FR-22, 30 s)

// Stop task (aperiodic): sleeps on Safety's stopSemaphore. When Safety gives it (an obstacle just
// appeared), it stops the motors at once if Motion is driving forward, without waiting for
// Motion's next 10 ms cycle. motionTask then holds the stop while the obstacle flag is set.
extern const UBaseType_t STOP_TASK_PRIORITY; // 4: same as Safety, above Motion (3)
extern const BaseType_t STOP_TASK_CORE;
extern const uint32_t STOP_TASK_STACK;
extern TaskHandle_t stopTaskHandle;
void stopTask(void *param);

// ---------- Task configuration ----------
// Priorities: Safety + stop task 4, Motion 3, Delivery 2, Comm 1.
extern const uint32_t MOTION_PERIOD_MS;     // Motion runs 100 times per second.
extern const UBaseType_t MOTION_PRIORITY;   // 3: below Safety (4), above Delivery (2)
extern const BaseType_t MOTION_CORE;
extern const uint32_t MOTION_STACK;         // bytes on ESP32 FreeRTOS

// Task handle for the motion task in case it needs to be referenced later
extern TaskHandle_t motionTaskHandle;

// ---------- Task prototypes ----------
void motionTask(void *param);
