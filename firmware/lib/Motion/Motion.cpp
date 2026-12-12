#include "Motion.h"
#include "Motors.h"
#include "LineSensor.h"
#include "Events.h"
#include "Safety.h"   // obstacle flag (step 3)
#include "RobotLog.h"      // logPrint / logPrintf: Serial + the web log
#include <string.h>  // strcmp for the debug print

// Motion of the Final sketch (Arduino Sketches/Final sketch/Final.ino, Dec 11), split from its route
// table: the line following, the crossing and the turns are the same code with the same values.
// Delivery (step 4; src/main.cpp stands in for it) decides what to do at each event.

// ---------- Tuning ----------
// Step 1 values: frozen Dec 5 (tape on the floor).
const int32_t BASE_SPEED = 100;                  // 0..255 PWM. Can be negative
const uint32_t LOST_MS = 800;                    // Maximum amount of time a pattern reading of 000 is accepted before it is considered a line loss
const uint8_t EVENT_CONFIRM = 2;                 // same event pattern on N reads in a row
volatile bool DEBUG = true;                      // print a line on every pattern/action/state change (D toggles it)
const uint32_t SWEEP_FIRST_MS = 150;             // 000 with no known side: sweep one way this long, then the other 2x, then back
const uint32_t BRAKE_MS = 60;                    // on reaching the line (010) after a slide: slide the other way this long
                                                 // to cancel sideways momentum (less overshoot). 0 = off (old behaviour)
const uint32_t JUNCTION_IGNORE_MS = 600;         // after a crossing / a fault resume, ignore 011/110/111 this long (still on the junction tape)


// ---------- Drift correction ----------
// Dec 10 (banner): tried 65 (faster return to the line), but it zig-zagged more: back to the Dec 5 value.
// Wobbles side to side quickly (STEER_LEFT/STEER_RIGHT alternating) -> 45.
const int32_t STRAFE = 50;                       // sideways part (PWM) when correcting drift
// Dec 10: line following only SLID sideways, it never rotated, so the robot's heading drifted and
// it reached junctions tilted. If the line keeps moving to one side, the robot is pointing the other
// way: steering now also rotates a little TOWARD the line, which straightens the heading.
// Still tilted at junctions -> 25.  Zig-zags / overshoots the line more than before -> 8.  0 = off.
const int32_t YAW_CORR = 15;
const int32_t STRAIGHT_BIAS = 4;                 // constant slide (PWM), + = right: cancels the robot's left drift.
                                                 // Tune: in the log, time spent in 001 and 100 should be about equal

// Drift correction: dir +1 = slide right (line under the right side), -1 = slide left, 0 = straight.
// Forward at BASE_SPEED plus a sideways slide (mecanum strafe) plus a small rotation toward the line.
void steer(int dir) {
  driveMecanum(BASE_SPEED, dir * STRAFE + STRAIGHT_BIAS, dir * YAW_CORR);
}

// ---------- Junction actions (Final sketch) ----------
const uint32_t START_IGNORE_MS = 1000;    // ignore events while leaving the station mark (Delivery: FOLLOW param)
const uint32_t EVENT_STOP_MS = 500;       // stop at every event before acting
const uint32_t CROSS_MIN_MS = 150;        // STRAIGHT: drive straight, no corrections, at least this long...
const uint32_t CROSS_MAX_MS = 1000;       // ...until both outer sensors are off the junction tape (3 reads), or this long
const uint8_t CROSS_CLEAR_READS = 3;      // outer sensors clear for this many reads = past the junction
// TURN geometry. SENSOR_AHEAD_CM: distance from the centre IR sensor to the robot's turning centre
// (the middle of the four wheels). The robot must drive that far (plus half the junction block) after
// detecting a junction, so it rotates with its centre over the junction and the sensors land on the branch.
const float SENSOR_AHEAD_CM = 14.6;       // measured Dec 8: 145.6 mm from the sensor tip to the turning centre
// Dec 11: re-measured on the banner, station -> J1 (~52 cm) in ~1.57 s (1.59/1.58/1.60/1.54) = ~33 cm/s.
// Was 28.0 (1.85 s), measured before SLOW_PAIR_GAIN sped up FL/RR. With 28 the robot advanced ~3 cm
// too far, rotated about a point past the junction and overshot every turn (SE after right, SW after left).
// Still overshoots -> ADVANCE_EXTRA_MS -30 per step (~1 cm). Under-rotates (after a RIGHT turn the log
// shows 110 -> 010 -> 011) -> raise ADVANCE_EXTRA_MS.
const float SPEED_CM_S = 33.0;
// Dec 9: the old +100 ms (start from standstill) moved the centre ~2.8 cm past the junction, so the
// sensor met the branch ~11 degrees past 90. Start at +0 and calibrate: from the real detection
// position, after ADVANCE the robot's centre should sit over the junction. 20 ms = ~5.6 mm.
const int32_t ADVANCE_EXTRA_MS = 0;      // can be negative
const uint32_t ADVANCE_MS = (uint32_t)((SENSOR_AHEAD_CM + 2.5) * 1000.0 / SPEED_CM_S + ADVANCE_EXTRA_MS); // ~518
const int32_t TURN_SPEED = 110;           // TURN: rotation PWM
const int32_t TURN_SLOW_SPEED = 75;       // TURN: rotation PWM once the search starts,
                                          // so the centre sensor creeps onto the line instead of sweeping past
                                          // (Dec 9: at full speed the left turn overshot the branch).
                                          // Robot stalls before the line -> raise to 85.
// Dec 11: was 400. A 90-degree turn at TURN_SPEED takes ~800 ms; 550 = ~60-65 degrees fast and blind, then the rest at
// TURN_SLOW_SPEED looking for 010. Logs "Searching ... at N ms" then "done in M ms": if M - N is long (> ~600 ms),
// raise to 600-650. If the centre sensor is already past the line when the search starts (overshoot), lower to 500.
const uint32_t TURN_MIN_MS = 550;         // TURN: rotate fast and ignore the sensors this long
const uint32_t TURN_TIMEOUT_MS = 3000;    // TURN: give up (fault) if no line is found
const uint32_t TURN_BRAKE_MS = 50;        // TURN: counter-rotate this long after finding the line (0 = off).
                                          // Dec 8 logs: every turn kept rotating past the line after the stop
const uint32_t SETTLE_MS = 200;           // TURN: stand still after the turn

// ---------- Acquire phase after every turn (Dec 11) ----------
// The turn ends when the centre sensor reads 010, but that says nothing about the heading: the robot could be
// 10-20 degrees off, and line following (mostly sideways sliding) can't fix a heading. ACQUIRE creeps forward and
// steers by ROTATING toward the line (sensors are 14.6 cm ahead of the turning centre: ~2.5 mm per degree), which
// fixes the heading, then hands over to normal line following.
const int32_t ACQ_SPEED = 70;            // forward PWM while acquiring (slower than BASE_SPEED)
const int32_t ACQ_YAW = 45;              // rotation PWM added on 001/100 (half on 011/110). Robot zig-zags -> 35. Too weak -> 55
const int32_t ACQ_SEARCH_YAW = 75;       // 000: rotate in place toward the side the line was last seen (stalls -> 85)
const uint32_t ACQ_MIN_MS = 600;         // acquire at least this long...
const uint8_t ACQ_STABLE_READS = 20;     // ...and until the centre sensor alone (010) for this many reads in a row
const uint32_t ACQ_MAX_MS = 2500;        // then follow anyway
const uint32_t ACQ_FLIP_MS = 400;        // 000 search: after this long rotate the other way
const uint32_t ACQ_LOST_MS = 1400;       // 000 search: give up (LINE_LOST fault)
const uint32_t ACQ_EXIT_IGNORE_MS = 200; // ignore junction events this long after ACQUIRE ends

// ---------- U-turn (return trip; dropped Dec 11, future work: needs heading sensing, e.g. an IMU) ----------
const uint32_t UTURN_MIN_MS = 2 * TURN_MIN_MS; // ignore the centre sensor this long (~90 degrees)
const uint32_t UTURN_TIMEOUT_MS = 5000;   // give up (fault) if no line is found
// After the U-turn, events are ignored until the sensors have read the narrow branch line
// (100/010/001) UTURN_LINE_READS times in a row. Right after the rotation the robot can sit at an
// angle across the branch line, which reads 110/111 like a junction (Dec 8: taken as the T, robot drove
// past the main line). The real T block is ~14 cm further on, so the narrow line is always seen first.
const uint8_t UTURN_LINE_READS = 3;
const uint32_t RETURN_ADVANCE_EXTRA_MS = (uint32_t)(7.5 * 1000.0 / SPEED_CM_S); // Delivery: extra advance at the first
                                          // event on the way back (T / corner): the 10 cm block is met ~7.5 cm earlier
                                          // than on the way out (block length vs block width)
const int32_t WHEEL_TEST_SPEED = TURN_SPEED; // wheel test: PWM

// ---------- Obstacle stop (step 3) ----------
const uint32_t BLOCKED_MS = 30000;        // FR-22 / NFR-05: stopped for an obstacle this long -> EV_PATH_BLOCKED.
                                          // The return to station is future work (Dec 11), so Motion keeps waiting.

// ---------- Task configuration ----------
// Priorities: Safety + stop task 4, Motion 3, Delivery 2, Comm 1.
const uint32_t MOTION_PERIOD_MS = 10;       // Motion runs 100 times per second.
const UBaseType_t MOTION_PRIORITY = 3;      // below Safety (4), above Delivery (2)
const BaseType_t MOTION_CORE = 1;
const uint32_t MOTION_STACK = 4096;         // bytes on ESP32 FreeRTOS

const UBaseType_t STOP_TASK_PRIORITY = 4;   // same as Safety: runs as soon as Safety blocks, before Motion (3)
const BaseType_t STOP_TASK_CORE = 1;
const uint32_t STOP_TASK_STACK = 4096;
TaskHandle_t stopTaskHandle;

// ---------- Manual drive (joystick) ----------
const int MANUAL_MAX_PWM = 200;           // cap on each joystick axis
const uint32_t MANUAL_TIMEOUT_MS = 400;   // no update for this long -> motors stop (Wi-Fi drop safety)
static int manualF = 0, manualS = 0, manualT = 0;
static TickType_t manualAt = 0;
static SemaphoreHandle_t manualMutex = NULL;  // web task (core 0) writes, Motion (core 1) reads

// Task handle for the motion task in case it needs to be referenced later
TaskHandle_t motionTaskHandle;

// Queues (created in setup())
QueueHandle_t motionCmdQueue = NULL;    // Delivery -> Motion
QueueHandle_t motionEventQueue = NULL;  // Motion -> Delivery

// ---------- Motion state (file scope: only motionTask uses it) ----------
enum MotionState : uint8_t { MS_IDLE, MS_FOLLOW, MS_EVENT_STOP, MS_CROSS, MS_ADVANCE, MS_ROTATE,
                             MS_TURN_BRAKE, MS_SETTLE, MS_ACQUIRE, MS_FAULT, MS_MANUAL };

static const char *stateName(MotionState s) {
  switch (s) {
    case MS_IDLE:       return "IDLE";
    case MS_FOLLOW:     return "FOLLOW";
    case MS_EVENT_STOP: return "EVENT_STOP";
    case MS_CROSS:      return "CROSS";
    case MS_ADVANCE:    return "ADVANCE";
    case MS_ROTATE:     return "ROTATE";
    case MS_TURN_BRAKE: return "TURN_BRAKE";
    case MS_SETTLE:     return "SETTLE";
    case MS_ACQUIRE:    return "ACQUIRE";
    case MS_MANUAL:     return "MANUAL";
    default:            return "FAULT";
  }
}

static MotionState state = MS_IDLE;
static TickType_t stateUntil = 0;      // tick-count deadline of the current timed state
static TickType_t ignoreUntil = 0;     // tick-count deadline: ignore 011/110/111 until then
static bool haveCmd = false;           // EVENT_STOP: Delivery's command arrived, done once EVENT_STOP_MS has passed
static MotionCmd pendingCmd = {MC_STOP, 0};

static int turnDir = 0;                // +1 right, -1 left
static TickType_t turnStart = 0;
static uint8_t onLineCount = 0;        // consecutive reads with only the centre sensor on a line (ROTATE)
static uint8_t clearCount = 0;         // consecutive reads with both outer sensors off the tape (CROSS)
static TickType_t crossStart = 0;
static bool slowing = false;           // ROTATE: searching for the line at TURN_SLOW_SPEED
static bool turnStartCleared = false;  // ROTATE (90-degree turns): sensors have read 000 = left the old line/junction
static bool minChecked = false;        // TURN_MIN_MS just passed: check where the centre sensor is
static bool isUTurn = false;           // current rotation is the U-turn at the room
static uint32_t turnMinMs = TURN_MIN_MS;
static uint32_t turnTimeoutMs = TURN_TIMEOUT_MS;
static bool lineFirst = false;         // after the U-turn: ignore events until the narrow line is seen
static uint8_t lineReads = 0;          // consecutive narrow-line reads (100/010/001) while lineFirst
static TickType_t acqStart = 0;        // ACQUIRE: start time
static TickType_t acqZeroSince = 0;    // ACQUIRE: start of the current 000 stretch (0 = line seen)
static int acqSide = 0;                // ACQUIRE: side the line was last seen (+1 right, -1 left)
static uint8_t acqStable = 0;          // ACQUIRE: consecutive 010 reads

// Line following memory (same meaning as in step 1)
static int lastSteer = 0;              // -1 left, 0 straight, +1 right
static int lastSide = 0;               // outer sensor that last saw the line: -1 left, +1 right, 0 unknown
static int slideDir = 0;               // direction of the last sideways correction (-1 left, +1 right, 0 none): used by the brake
static TickType_t brakeUntil = 0;      // tick-count deadline: end of the counter-slide
static int brakeDir = 0;               // counter-slide direction for the current 010 stretch (0 = no brake)
static int sweepFirst = 1;             // 000 sweep: which way to try first (+1 right)
static TickType_t zeroSince = 0;       // tick count when 000 started (0 = line seen)

// Stop reasons (step 3 obstacle, step 4 website stop)
static bool adminPaused = false;       // website "stop" (MC_PAUSE) until MC_RESUME / MC_STOP
static bool paused = false;            // holding for a stop reason
static TickType_t pauseStart = 0;      // tick count when the hold started
static TickType_t obstacleSince = 0;   // tick count when the current obstacle hold started (0 = none)
static bool blockedReported = false;   // EV_PATH_BLOCKED already sent for this obstacle

// ---------- Helpers ----------
static TickType_t now() { return xTaskGetTickCount(); }
static bool passed(TickType_t deadline) { return (int32_t)(now() - deadline) >= 0; }

const char *motionStateName() { return stateName(state); }

bool motionBegin() {
  motionCmdQueue = xQueueCreate(8, sizeof(MotionCmd));
  motionEventQueue = xQueueCreate(8, sizeof(LineEvent));
  manualMutex = xSemaphoreCreateMutex();
  return motionCmdQueue != NULL && motionEventQueue != NULL && manualMutex != NULL;
}

void motionSetManual(int forward, int sideways, int turn) {
  xSemaphoreTake(manualMutex, portMAX_DELAY);
  manualF = constrain(forward, -MANUAL_MAX_PWM, MANUAL_MAX_PWM);
  manualS = constrain(sideways, -MANUAL_MAX_PWM, MANUAL_MAX_PWM);
  manualT = constrain(turn, -MANUAL_MAX_PWM, MANUAL_MAX_PWM);
  manualAt = now();
  xSemaphoreGive(manualMutex);
}

static void enterState(MotionState s, uint32_t forMs) {
  state = s;
  stateUntil = now() + pdMS_TO_TICKS(forMs);
}

// Forget the line-following memory (after a stop, a crossing or a turn)
static void resetFollow(int firstSweep) {
  lastSteer = 0;
  lastSide = 0;
  slideDir = 0;
  brakeDir = 0;
  zeroSince = 0;
  sweepFirst = firstSweep;
}

// ---------- Obstacle stop (step 3) ----------
// States in which the robot drives forward: an obstacle ahead must stop it here.
static bool drivesForward(MotionState s) {
  return s == MS_FOLLOW || s == MS_CROSS || s == MS_ADVANCE || s == MS_ACQUIRE;
}

// Stop task (aperiodic, priority 4): woken by Safety right after an obstacle is detected: motors off at once.
// Reading `state` from this task is safe: it is one byte. If Motion was interrupted in the middle
// of a motor write, it may finish that write, but its next cycle (at most 10 ms later) holds the stop.
void stopTask(void *param) {
  (void) param;
  while (1) {
    // Blocked here (uses no CPU) until Safety gives the semaphore.
    if (xSemaphoreTake(stopSemaphore, portMAX_DELAY) == pdTRUE) {
      if (drivesForward(state)) {
        drive(0, 0);
      }
    }
  }
}

// After a hold, move every deadline and start time forward by the paused time, so the state goes on
// exactly where it stopped (an ADVANCE does not end early, a turn does not time out, the 000 timer does
// not count the pause). A deadline that had already passed before the hold stays passed.
static void shiftTimers(TickType_t d) {
  stateUntil += d;
  ignoreUntil += d;
  brakeUntil += d;
  crossStart += d;
  turnStart += d;
  acqStart += d;
  if (zeroSince != 0) zeroSince += d;        // 0 = timer not running
  if (acqZeroSince != 0) acqZeroSince += d;
}

// Report an event to Delivery. The queue is never full in practice (one event per stop); if it is, the
// event is printed and dropped rather than blocking Motion.
static void reportEvent(LineEvent ev) {
  if (motionEventQueue == NULL || xQueueSend(motionEventQueue, &ev, 0) != pdTRUE) {
    logPrintf("WARNING: event %s not sent (event queue full)\r\n", eventName(ev));
  }
}

static void startTurn(int dir, uint32_t extraAdvanceMs) {
  turnDir = dir;
  isUTurn = false;
  turnMinMs = TURN_MIN_MS;
  turnTimeoutMs = TURN_TIMEOUT_MS;
  uint32_t advance = ADVANCE_MS + extraAdvanceMs;  // extra: the T / corner on the way back (Delivery decides)
  enterState(MS_ADVANCE, advance);
  logPrintf("Turn %s: advance %lu ms\r\n", dir > 0 ? "RIGHT" : "LEFT", (unsigned long)advance);
}

// U-turn on the spot (no advance): the line the robot came along is found again after ~180 degrees
static void startUTurn() {
  turnDir = 1;
  isUTurn = true;
  turnMinMs = UTURN_MIN_MS;
  turnTimeoutMs = UTURN_TIMEOUT_MS;
  state = MS_ROTATE;
  turnStart = now();
  onLineCount = 0;
  slowing = false;
  turnStartCleared = false;
  minChecked = false;
  logPrint("U-turn\r\n");
}

// Wheel test: each wheel forward 1 s, then reverse 1 s, one at a time. Blocking: diagnostic only.
// Rotating needs two wheels in REVERSE (left turn: FL + RL, right turn: FR + RR), which line following
// never uses. A wheel that is weak or dead in reverse makes the robot slide sideways instead of turning.
static void wheelTest() {
  const Motor wheels[4] = {FL, FR, RL, RR};
  const char *names[4] = {"FL (front-left)", "FR (front-right)", "RL (rear-left)", "RR (rear-right)"};
  drive(0, 0);
  for (int i = 0; i < 4; i++) {
    logPrintf("Wheel test: %s FORWARD\r\n", names[i]);
    setMotor(wheels[i], WHEEL_TEST_SPEED);
    vTaskDelay(pdMS_TO_TICKS(1000));
    setMotor(wheels[i], 0);
    vTaskDelay(pdMS_TO_TICKS(300));
    logPrintf("Wheel test: %s REVERSE\r\n", names[i]);
    setMotor(wheels[i], -WHEEL_TEST_SPEED);
    vTaskDelay(pdMS_TO_TICKS(1000));
    setMotor(wheels[i], 0);
    vTaskDelay(pdMS_TO_TICKS(500));
  }
  logPrint("Wheel test done.\r\n");
}

// Do a command from Delivery now
static void runCommand(const MotionCmd &c) {
  switch (c.type) {
    case MC_STOP:
      drive(0, 0);
      adminPaused = false;
      state = MS_IDLE;
      break;
    case MC_PAUSE:                        // website stop: holdForStop() keeps the robot still
      adminPaused = true;
      drive(0, 0);
      break;
    case MC_RESUME:
      adminPaused = false;                // holdForStop() shifts the timers on the next cycle
      break;
    case MC_MANUAL:
      adminPaused = false;
      state = MS_MANUAL;
      logPrint("=== Manual drive (joystick). STOP ends it ===\r\n");
      break;
    case MC_FOLLOW:                       // start of a run, a test, or carry on after a fault
      resetFollow(1);
      lineFirst = false;
      ignoreUntil = now() + pdMS_TO_TICKS(c.param);
      state = MS_FOLLOW;
      break;
    case MC_STRAIGHT:                     // straight across the junction, no corrections
      state = MS_CROSS;
      crossStart = now();
      clearCount = 0;
      break;
    case MC_TURN_RIGHT:
    case MC_TURN_LEFT:
      startTurn(c.type == MC_TURN_RIGHT ? 1 : -1, c.param);
      break;
    case MC_UTURN:
      startUTurn();
      break;
    case MC_WHEEL_TEST:
      state = MS_IDLE;
      wheelTest();
      break;
  }
}

// Commands from Delivery. STOP acts at once. At an event (EVENT_STOP) any other command waits until the
// robot has stood still for EVENT_STOP_MS (same timing as the Final sketch); otherwise it acts at once.
static void readCommands() {
  MotionCmd c;
  while (motionCmdQueue != NULL && xQueueReceive(motionCmdQueue, &c, 0) == pdTRUE) {
    // At an event, a route command waits until the robot has stood still for EVENT_STOP_MS.
    // STOP, PAUSE, RESUME and MANUAL always act at once.
    bool immediate = (c.type == MC_STOP || c.type == MC_PAUSE || c.type == MC_RESUME || c.type == MC_MANUAL);
    if (state == MS_EVENT_STOP && !immediate) {
      pendingCmd = c;
      haveCmd = true;
    } else {
      if (c.type != MC_PAUSE && c.type != MC_RESUME) {
        haveCmd = false;   // a new action replaces a waiting one; PAUSE/RESUME keep it
      }
      runCommand(c);
    }
  }
}

// Step 1 line following for one cycle. Returns a confirmed event (EV_NONE otherwise).
static LineEvent followLine(uint8_t p, int sameCount, const char *&action) {
  if (lineFirst) {
    bool narrow = (p == 0b100 || p == 0b010 || p == 0b001);
    lineReads = narrow ? lineReads + 1 : 0;
    if (lineReads >= UTURN_LINE_READS) {
      lineFirst = false;
      logPrint("On the branch line: events enabled.\r\n");
    }
  }
  // Just left a junction (or the station mark): the sensors are still over the tape (which can read
  // 011, 110 or 111), so these are ignored. Marks are always far from junctions, so no real mark is missed.
  bool ignoring = !passed(ignoreUntil) || lineFirst;

  // Any tape under a sensor: the line is not lost, restart the 000 timer
  if (p != 0b000) {
    zeroSince = 0;
  }

  switch (p) {
    case 0b001:
      steer(1); // Steer right
      action = "STEER_RIGHT";
      lastSteer = 1;
      slideDir = 1;
      lastSide = 1;
      break;
    case 0b100:
      steer(-1); // Steer left
      action = "STEER_LEFT";
      lastSteer = -1;
      slideDir = -1;
      lastSide = -1;
      break;
    case 0b010:
      if (sameCount == 1) {          // just reached the line: still sliding sideways from the correction
        brakeDir = -slideDir;        // counter-slide briefly so the robot stops on the line instead of passing it
        brakeUntil = now() + pdMS_TO_TICKS(BRAKE_MS);
      }
      if (BRAKE_MS > 0 && brakeDir != 0 && !passed(brakeUntil)) {
        steer(brakeDir);
        action = "STRAIGHT_BRAKE";
      } else {
        steer(0); // Straight
        action = "STRAIGHT";
      }
      slideDir = 0;
      lastSteer = 0;
      break;
    case 0b000:
      if (zeroSince == 0) { // 000 just started: start the timer before checking it
        zeroSince = now();
      }
      if (now() - zeroSince > pdMS_TO_TICKS(LOST_MS)) { // current tick - last tick since 000 reading > max tick for line loss
        drive(0, 0);
        action = "LINE_LOST";
        return EV_LINE_LOST;
      } else if (lastSteer != 0) {
        // Line went past an outer sensor: keep correcting the same way
        action = "000_KEEP_LAST_STEER";
        steer(lastSteer);
        slideDir = lastSteer;
      } else if (lastSide != 0) {
        // Line left the centre sensor into the gap between sensors (narrow tape).
        // The robot was last correcting towards lastSide and overshot, so the line is now on the
        // other side: correct that way instead of driving straight with the line hidden in the gap.
        action = "000_GAP_SEARCH";
        steer(-lastSide);
        slideDir = -lastSide;
      } else {
        // Side unknown (just started, or just left a junction): sweep one way, then the other,
        // then back again, each sweep wider, until a sensor finds the line or LOST_MS runs out.
        TickType_t inZero = now() - zeroSince;
        int dir = (inZero < pdMS_TO_TICKS(SWEEP_FIRST_MS)) ? sweepFirst
                : (inZero < pdMS_TO_TICKS(3 * SWEEP_FIRST_MS)) ? -sweepFirst : sweepFirst;
        action = (dir > 0) ? "000_SWEEP_RIGHT" : "000_SWEEP_LEFT";
        steer(dir);
        slideDir = dir;
      }
      break;
    case 0b011:
      // With the narrowed tape, drift no longer reads 011: a 011 held for EVENT_CONFIRM reads is a junction.
      if (ignoring) {
        steer(0); // still crossing the junction: go straight
        lastSteer = 0;
        action = "BRANCH_RIGHT_IGNORED";
      } else if (sameCount >= EVENT_CONFIRM) {
        drive(0, 0);
        action = "BRANCH_RIGHT";
        return EV_BRANCH_RIGHT;
      } else {
        steer(1); // tape under centre + right: robot is left of the line, correct right
        lastSteer = 1;
        action = "BRANCH_RIGHT_UNCONFIRMED";
      }
      break;
    case 0b110:
      // Same as 011: a 110 held for EVENT_CONFIRM reads is a junction.
      if (ignoring) {
        steer(0); // still crossing the junction: go straight
        lastSteer = 0;
        action = "BRANCH_LEFT_IGNORED";
      } else if (sameCount >= EVENT_CONFIRM) {
        drive(0, 0);
        action = "BRANCH_LEFT";
        return EV_BRANCH_LEFT;
      } else {
        steer(-1); // tape under centre + left: robot is right of the line, correct left
        lastSteer = -1;
        action = "BRANCH_LEFT_UNCONFIRMED";
      }
      break;
    case 0b111:
      // A mark, or a junction block read by all three sensors: Delivery uses the event count to tell them apart.
      if (ignoring) {
        steer(0); // still on the junction block: go straight
        lastSteer = 0;
        action = "MARK_IGNORED";
      } else if (sameCount >= EVENT_CONFIRM) {
        drive(0, 0);
        action = "MARK";
        return EV_MARK;
      } else {
        steer(0);
        action = "MARK_UNCONFIRMED";
      }
      break;
    default:  // 101: both outer sensors on black, centre not: only happens on a junction block
      steer(0);
      action = "INVALID_STRAIGHT";
      break;
  }
  return EV_NONE;
}

// One cycle of the stop hold (obstacle or website stop). Returns true while the robot must stay stopped
// (the state machine is skipped this cycle); on the first cycle after every reason is gone, shifts the
// timers and returns false, so the state continues where it stopped.
static bool holdForStop(const char *&action) {
  bool obstacleHold = obstacle && drivesForward(state);
  if (adminPaused || obstacleHold) {
    if (!paused) {
      paused = true;
      pauseStart = now();
      logPrintf("Motion: stopped (%s) in %s\r\n", adminPaused ? "website stop" : "obstacle", stateName(state));
    }
    drive(0, 0);
    action = adminPaused ? "WEBSITE_STOP" : "OBSTACLE_STOP";
    // FR-22: count only the time stopped by an obstacle
    if (obstacleHold) {
      if (obstacleSince == 0) {
        obstacleSince = now();
        blockedReported = false;
      }
      if (!blockedReported && (now() - obstacleSince) >= pdMS_TO_TICKS(BLOCKED_MS)) {
        blockedReported = true;
        logPrintf("Motion: path blocked for %lu s\r\n", (unsigned long)(BLOCKED_MS / 1000));
        reportEvent(EV_PATH_BLOCKED);
      }
    } else {
      obstacleSince = 0;
    }
    return true;
  }
  obstacleSince = 0;
  if (paused) {
    TickType_t d = now() - pauseStart;
    shiftTimers(d);
    paused = false;
    logPrintf("Motion: resuming %s after %lu ms\r\n", stateName(state), (unsigned long)(d * portTICK_PERIOD_MS));
  }
  return false;
}

// ---------- Motion task ----------
void motionTask(void *param) {
  (void) param;
  const TickType_t period = pdMS_TO_TICKS(MOTION_PERIOD_MS); // 10 ms → 10 ticks (ESP32 tick = 1 ms)
  TickType_t lastWake = now();        // reference point for the schedule
  uint8_t lastPattern = 0b010;
  int sameCount = 0;
  const char *lastAction = "";        // debug: print only when the action changes
  MotionState lastState = MS_IDLE;

  while (1) {
    // Read the pattern
    uint8_t p = readPattern(); 

    // Count consecutive identical reads (used to confirm events)
    if (p == lastPattern) {
      sameCount++;
    } else {
      sameCount = 1;
    }
    const char *action = "";          // debug: what this cycle decided

    readCommands();

    // A stop reason holds (obstacle ahead while driving forward, or website stop): stay stopped,
    // skip the state machine this cycle
    if (!holdForStop(action)) {
      switch (state) {
        case MS_IDLE:
        case MS_FAULT:
          drive(0, 0);
          action = "STOPPED";
          break;

        case MS_MANUAL: {  // joystick from the test page; no obstacle stop (a person is driving)
          int f, sd, t;
          TickType_t at;
          xSemaphoreTake(manualMutex, portMAX_DELAY);
          f = manualF; sd = manualS; t = manualT; at = manualAt;
          xSemaphoreGive(manualMutex);
          if ((now() - at) > pdMS_TO_TICKS(MANUAL_TIMEOUT_MS)) {
            drive(0, 0);
            action = "MANUAL_TIMEOUT";
          } else {
            driveMecanum(f, sd, t);
            action = (f || sd || t) ? "MANUAL" : "MANUAL_IDLE";
          }
          break;
        }

        case MS_FOLLOW: {
          LineEvent ev = followLine(p, sameCount, action);
          if (ev == EV_LINE_LOST) {
            logPrint("FAULT: line lost.\r\n");
            state = MS_FAULT;
            reportEvent(EV_LINE_LOST);
          } else if (ev != EV_NONE) {
            // Stopped on the event: tell Delivery, wait for its command (at least EVENT_STOP_MS)
            logPrintf("Event: %s (pattern %d%d%d)\r\n", eventName(ev), (p >> 2) & 1, (p >> 1) & 1, p & 1);
            haveCmd = false;
            enterState(MS_EVENT_STOP, EVENT_STOP_MS);
            reportEvent(ev);
          }
          break;
        }

        case MS_EVENT_STOP:
          drive(0, 0);
          action = "EVENT_STOP";
          if (passed(stateUntil) && haveCmd) {
            haveCmd = false;
            runCommand(pendingCmd);
          }
          break;

        case MS_CROSS: {  // straight across the junction, no corrections (don't follow the branch)
          steer(0);
          action = "CROSS";
          uint32_t elapsed = (now() - crossStart) * portTICK_PERIOD_MS;
          bool outerClear = ((p & 0b101) == 0);  // left and right sensors both off the tape
          clearCount = outerClear ? clearCount + 1 : 0;
          bool done = (elapsed >= CROSS_MIN_MS && clearCount >= CROSS_CLEAR_READS) || elapsed >= CROSS_MAX_MS;
          if (done) {
            logPrintf("Crossed in %lu ms%s\r\n", (unsigned long)elapsed,
                          clearCount >= CROSS_CLEAR_READS ? "" : " (CROSS_MAX_MS reached: outer sensor still on tape)");
            resetFollow(1);
            ignoreUntil = now() + pdMS_TO_TICKS(JUNCTION_IGNORE_MS);
            state = MS_FOLLOW;
          }
          break;
        }

        case MS_ADVANCE: {  // put the robot's centre over the junction
          // Dec 11: was blind (straight); the robot drifted off the line (000) and rotated off-centre, so the
          // sensors landed on the junction block. Now it slides back toward the main line on 001/100 (same
          // forward speed, so the advance distance is unchanged); anything else (block, line end) = straight.
          int dir = (p == 0b001) ? 1 : (p == 0b100) ? -1 : 0;
          steer(dir);
          action = (dir == 0) ? "ADVANCE" : (dir > 0 ? "ADVANCE_RIGHT" : "ADVANCE_LEFT");
          if (passed(stateUntil)) {
            state = MS_ROTATE;
            turnStart = now();
            onLineCount = 0;
            slowing = false;
            turnStartCleared = false;
            minChecked = false;
          }
          break;
        }

        case MS_ROTATE: {
          driveMecanum(0, 0, turnDir * (slowing ? TURN_SLOW_SPEED : TURN_SPEED));
          action = slowing ? "ROTATE_SLOW" : "ROTATE";
          uint32_t elapsed = (now() - turnStart) * portTICK_PERIOD_MS;
          bool centreOn = (p >> 1) & 1;
          // 90-degree turns: the new branch only counts after the sensors have left the old line (000)
          if (!isUTurn && !turnStartCleared && p == 0b000) {
            turnStartCleared = true;
            logPrintf("Left the junction at %lu ms\r\n", (unsigned long)elapsed);
          }
          if (elapsed >= turnTimeoutMs) {
            drive(0, 0);
            state = MS_FAULT;
            logPrintf("FAULT: no line found after %lu ms of rotation (check %s).\r\n",
                          (unsigned long)elapsed, isUTurn ? "UTURN_MIN_MS / UTURN_TIMEOUT_MS" : "TURN_MIN_MS / TURN_TIMEOUT_MS");
            reportEvent(EV_TURN_FAILED);
          } else if (elapsed >= turnMinMs) {
            if (!minChecked) {
              minChecked = true;
              if (centreOn) {
                logPrintf("WARNING: centre sensor already on a line when %s ended (see tuning notes).\r\n",
                              isUTurn ? "UTURN_MIN_MS" : "TURN_MIN_MS");
              }
            }
            // Dec 11: fast and blind until TURN_MIN_MS, then rotate SLOWLY and stop on the narrow line only (010, 2 reads).
            // The old rule (outer sensor 2 reads, then centre) missed the 1.4 cm line at full speed: it crosses in
            // one read (Room A run: 360 degrees). 010 = only the centre sensor on tape: the 1.4 cm branch line,
            // not the 5 cm junction block (which covers two or three sensors). 90-degree turns still need 000 first
            // (left the old line, Dec 9: "done in 410 ms" on the old line).
            bool canDetectBranch = isUTurn || turnStartCleared;
            if (!slowing && canDetectBranch) {
              slowing = true;
              logPrintf("Searching for the line at %lu ms: slowing to %d\r\n",
                            (unsigned long)elapsed, (int)TURN_SLOW_SPEED);
            }
            onLineCount = (slowing && p == 0b010) ? onLineCount + 1 : 0;
            if (onLineCount >= 2) {
              if (isUTurn) {
                logPrintf("U-turn done in %lu ms\r\n", (unsigned long)elapsed);
              } else {
                logPrintf("Turn %s done in %lu ms\r\n", turnDir > 0 ? "RIGHT" : "LEFT", (unsigned long)elapsed);
              }
              if (TURN_BRAKE_MS > 0) {
                enterState(MS_TURN_BRAKE, TURN_BRAKE_MS);
              } else {
                drive(0, 0);
                enterState(MS_SETTLE, SETTLE_MS);
              }
            }
          }
          break;
        }

        case MS_TURN_BRAKE:  // short counter-rotation to stop on the line (at the speed we were turning)
          driveMecanum(0, 0, -turnDir * (slowing ? TURN_SLOW_SPEED : TURN_SPEED));
          action = "TURN_BRAKE";
          if (passed(stateUntil)) {
            drive(0, 0);
            enterState(MS_SETTLE, SETTLE_MS);
          }
          break;

        case MS_SETTLE:
          drive(0, 0);
          action = "SETTLE";
          if (passed(stateUntil)) {
            // -> ACQUIRE (Dec 11). Best first guess for a lost line: the turn overshot, so it is behind the turn.
            acqStart = now();
            acqZeroSince = 0;
            acqSide = -turnDir;
            acqStable = 0;
            state = MS_ACQUIRE;
          }
          break;

        case MS_ACQUIRE: {
          uint32_t elapsed = (now() - acqStart) * portTICK_PERIOD_MS;
          int yaw = 0;
          bool search = false;
          switch (p) {
            case 0b010: yaw = 0;            acqStable++; break;
            case 0b001: yaw = ACQ_YAW;      acqSide = 1;  acqStable = 0; break;
            case 0b011: yaw = ACQ_YAW / 2;  acqSide = 1;  acqStable = 0; break;
            case 0b100: yaw = -ACQ_YAW;     acqSide = -1; acqStable = 0; break;
            case 0b110: yaw = -ACQ_YAW / 2; acqSide = -1; acqStable = 0; break;
            case 0b000: search = true;      acqStable = 0; break;
            default:    yaw = 0;            acqStable = 0; break;   // 111 / 101: straight
          }
          if (!search) {
            acqZeroSince = 0;
            driveMecanum(ACQ_SPEED, STRAIGHT_BIAS, yaw);
            action = (yaw == 0) ? "ACQ_STRAIGHT" : (yaw > 0 ? "ACQ_ROT_RIGHT" : "ACQ_ROT_LEFT");
          } else {
            if (acqZeroSince == 0) acqZeroSince = now();
            uint32_t inZero = (now() - acqZeroSince) * portTICK_PERIOD_MS;
            int side = (acqSide != 0) ? acqSide : -turnDir;
            if (inZero >= ACQ_FLIP_MS) side = -side;
            driveMecanum(0, 0, side * ACQ_SEARCH_YAW);
            action = (side > 0) ? "ACQ_SEARCH_RIGHT" : "ACQ_SEARCH_LEFT";
            if (inZero >= ACQ_LOST_MS) {
              drive(0, 0);
              state = MS_FAULT;
              logPrint("FAULT: line not found after the turn (ACQUIRE).\r\n");
              reportEvent(EV_LINE_LOST);
              break;
            }
          }
          bool stable = elapsed >= ACQ_MIN_MS && acqStable >= ACQ_STABLE_READS;
          if (stable || elapsed >= ACQ_MAX_MS) {
            logPrintf("Acquired the line in %lu ms%s\r\n", (unsigned long)elapsed,
                          stable ? "" : " (ACQ_MAX_MS reached, following anyway)");
            resetFollow(acqSide != 0 ? acqSide : -turnDir);
            if (isUTurn) {
              lineFirst = true;     // ignore events until the narrow branch line is under the sensors
              lineReads = 0;
              ignoreUntil = now();
            } else {
              ignoreUntil = now() + pdMS_TO_TICKS(ACQ_EXIT_IGNORE_MS);
            }
            state = MS_FOLLOW;
          }
          break;
        }
      }
    }

    // Debug: one line when the pattern, the action or the state changes
    // Manual drive: no line per pattern change (it flooded the log buffer, Dec 11)
    bool patternChanged = (p != lastPattern) && state != MS_MANUAL;
    if (DEBUG && (patternChanged || strcmp(action, lastAction) != 0 || state != lastState)) {
      // p = L C R sensor bits (1 = tape under the sensor). FL..RR = commanded PWM, before the gains in setMotor()
      logPrintf("t=%lu [%s] p=%d%d%d n=%d -> %s FL=%d FR=%d RL=%d RR=%d\r\n",
                    (unsigned long)now(), stateName(state),
                    (p >> 2) & 1, (p >> 1) & 1, p & 1, sameCount, action, cmdFL, cmdFR, cmdRL, cmdRR);
      lastAction = action;
      lastState = state;
    }

    lastPattern = p; // remember this read for the next cycle

    vTaskDelayUntil(&lastWake, period);
  }
}
