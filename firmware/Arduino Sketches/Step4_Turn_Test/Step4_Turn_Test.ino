// =====================================================================
// Step4_Turn_Test.ino: TEST sketch, junction turns and room stops
// ---------------------------------------------------------------------
// Purpose: prove the turning mechanism on the floor BEFORE step 4, so step 4 only has to
// move working logic into the Delivery task and the queues. Not part of the final firmware.
//
// Base: the frozen step 1 code (lib/Motors, lib/LineSensor, lib/Events, lib/Motion, Dec 5).
// Line following, event confirmation and all step 1 tuning values are UNCHANGED.
// What is new:
//   - A route table per room (count-based: event 1, 2, 3...; the pattern's side is not trusted).
//   - At every event the robot stops briefly (EVENT_STOP_MS), then does the route's action:
//       STRAIGHT -> drive straight with no corrections until both outer sensors are off the
//                   junction tape (CROSS_MIN_MS..CROSS_MAX_MS), then follow again
//       RIGHT/LEFT -> drive forward ADVANCE_MS (robot centre over the junction), rotate in place
//                     until the centre sensor finds the branch, settle, follow again
//       STOP       -> stop on the room mark (ARRIVED)
//   - Return trip (RETURN_TO_STATION = true): wait ARRIVE_WAIT_MS at the room, U-turn on the
//     spot, follow the return route table, stop on the station mark (HOME).
//   - Serial commands, so rooms can be tested without re-flashing.
//
// Routes (from the station): Room A: J1 right, then mark A.
//                            Room B: J1 straight, J2 left, then mark B.
//                            Room C: J1 straight, J2 straight, corner right, then mark C.
// Return routes (after the U-turn): A: T left, station.
//                                   B: T right, J1 straight, station.
//                                   C: corner left, J2 straight, J1 straight, station.
//   On the way back the robot meets the main line head-on (a T): it reads 111/011/110, which
//   the count-based table handles like any other event.
//
// Serial Monitor (115200), type a letter and press Enter:
//   A / B / C -> start a run to that room (put the robot on the station mark first)
//   R / L     -> turn right / left HERE (put the robot on a junction): tests one turn alone
//   U         -> U-turn HERE (put the robot on a room mark): tests the U-turn alone
//   W         -> wheel test: each wheel forward 1 s, then reverse 1 s (wheels off the ground, then on it)
//   X         -> stop
// With AUTO_START = true, a run to ROOM starts START_DELAY_MS after reset (EN button).
//
// How to tune (in this order):
//   1. Turn alone: put the robot on J1 so the sensors just touch the branch, type R.
//      - Log "Turn RIGHT done in N ms". Set TURN_MIN_MS to about half of N (it must end
//        after the sensor has left the main line and before it reaches the branch).
//      - "WARNING: centre sensor already on a line" -> TURN_MIN_MS too long or too short: the
//        sensor was still on the main line, or the robot had already reached the branch.
//      - After the turn the robot should sit ON the branch line. If it ends past the
//        branch (first patterns after a RIGHT turn are 100, after a LEFT turn 001):
//        set TURN_BRAKE_MS to 40, or lower TURN_SPEED.
//      - ADVANCE_MS is computed from SENSOR_AHEAD_CM: measure it first. If the turn still
//        finds the branch early (well before 90 degrees), raise SENSOR_AHEAD_CM; if it
//        overshoots the junction, lower it.
//      - Robot doesn't rotate / stalls: raise TURN_SPEED (110 -> 130).
//   2. U-turn alone: put the robot on a room mark, type U. Log "U-turn done in N ms" should be
//      about twice a 90-degree turn. UTURN_MIN_MS must end after ~90 degrees (default 2x TURN_MIN_MS).
//   3. Each room: 5 runs each for A, B, C. Pass: correct turns, stops on the mark, back at the station.
//
// Arduino IDE setup:
//   - Boards Manager: "esp32 by Espressif Systems" 3.3.x. Board: "DOIT ESP32 DEVKIT V1".
//   - GPIO 12 must be LOW at boot and GPIO 2 LOW while uploading (motor pins):
//     upload with the wheels off the ground.
// =====================================================================
#include <Arduino.h>
#include <string.h>  // strcmp for the debug print
#include <ctype.h>   // toupper for serial commands

// #####################################################################
// Types
// #####################################################################
// All types are declared here, before the first function: the Arduino IDE inserts
// function prototypes above the first function, so any type used in a function
// signature must already be declared by then.
struct Motor {
  uint8_t fwd;
  uint8_t rev;
};

enum LineEvent : uint8_t {
  EV_NONE = 0,
  EV_BRANCH_RIGHT = 1,  // 011
  EV_BRANCH_LEFT = 2,   // 110
  EV_MARK = 3,          // 111
  EV_LINE_LOST = 4,     // 000 for longer than LOST_MS
};

enum Action : uint8_t { ACT_STRAIGHT, ACT_RIGHT, ACT_LEFT, ACT_STOP };

enum RunState : uint8_t { RS_IDLE, RS_FOLLOW, RS_EVENT_STOP, RS_CROSS, RS_ADVANCE, RS_ROTATE,
                          RS_TURN_BRAKE, RS_SETTLE, RS_ARRIVED, RS_WAIT_ROOM, RS_HOME, RS_FAULT };

// #####################################################################
// Motors (copy of lib/Motors)
// #####################################################################
const Motor FR = {27, 26};   // A: front-right {IN3, IN4}
const Motor FL = {12, 13};   // B: front-left {IN1, IN2}
// Rear jumpers follow the wiring table: D2->IN1, D4->IN2, D16->IN3, D17->IN4.
// The rear motor wires are soldered to the OUT pins the opposite way round, so forward is the
// second IN of each pair (W test, Dec 9).
const Motor RR = {4, 2};     // C: rear-right {IN2, IN1}
const Motor RL = {17, 16};   // D: rear-left {IN4, IN3}

const int STRAFE_DIR = 1;    // -1 if "slide right" moves the robot left

// RL (rear-left) is mechanically stiff in reverse: harder to turn by hand that way (Dec 9).
// Rotating left needs RL in reverse; a stalled RL turns the rotation into a sideways slide.
// Reverse PWM on RL only is multiplied by this (110 * 1.5 = 165; capped at 255).
// Line following never reverses a wheel, so step 1 behaviour is unchanged.
// Tune with W (wheels lifted): RL reverse should start at once and look as fast as the others.
const float RL_REVERSE_GAIN = 1.5;

void setMotor(Motor m, int speed) {
  if (speed < 0 && m.fwd == RL.fwd) {
    speed = (int)(speed * RL_REVERSE_GAIN);
  }
  speed = constrain(speed, -255, 255);
  if (speed >= 0) {
    analogWrite(m.rev, 0);
    analogWrite(m.fwd, speed);
  } else {
    analogWrite(m.fwd, 0);
    analogWrite(m.rev, -speed);
  }
}

int cmdFL = 0;
int cmdFR = 0;
int cmdRL = 0;
int cmdRR = 0;

void drive(int left, int right) {
  cmdFL = left;
  cmdRL = left;
  cmdFR = right;
  cmdRR = right;
  setMotor(FL, left);
  setMotor(RL, left);
  setMotor(FR, right);
  setMotor(RR, right);
}

// forward > 0 = ahead, sideways > 0 = slide right, turn > 0 = rotate clockwise (right)
void driveMecanum(int forward, int sideways, int turn) {
  sideways *= STRAFE_DIR;
  int fl = forward + sideways + turn;
  int fr = forward - sideways - turn;
  int rl = forward - sideways + turn;
  int rr = forward + sideways - turn;
  int biggest = max(max(abs(fl), abs(fr)), max(abs(rl), abs(rr)));
  if (biggest > 255) {
    fl = fl * 255 / biggest;
    fr = fr * 255 / biggest;
    rl = rl * 255 / biggest;
    rr = rr * 255 / biggest;
  }
  cmdFL = fl;
  cmdFR = fr;
  cmdRL = rl;
  cmdRR = rr;
  setMotor(FL, fl);
  setMotor(FR, fr);
  setMotor(RL, rl);
  setMotor(RR, rr);
}

// #####################################################################
// LineSensor (copy of lib/LineSensor)
// #####################################################################
const uint8_t IR_PINS[3] = {34, 39, 36};  // left, centre, right

void lineSensorBegin() {
  pinMode(IR_PINS[0], INPUT);
  pinMode(IR_PINS[1], INPUT);
  pinMode(IR_PINS[2], INPUT);
}

// Returns bits L C R, 1 = tape under the sensor
uint8_t readPattern() {
  uint8_t p = 0;
  for (int i = 0; i < 3; i++) {
    p = (p << 1) | digitalRead(IR_PINS[i]);
  }
  return p;
}

// #####################################################################
// Events (copy of lib/Events)
// #####################################################################
const char *eventName(LineEvent e) {
  switch (e) {
    case EV_BRANCH_RIGHT: return "BRANCH_RIGHT";
    case EV_BRANCH_LEFT:  return "BRANCH_LEFT";
    case EV_MARK:         return "MARK";
    case EV_LINE_LOST:    return "LINE_LOST";
    default:              return "NONE";
  }
}

// #####################################################################
// Tuning
// #####################################################################
// ---------- Step 1 values: frozen, do not change ----------
const int32_t BASE_SPEED = 100;
const uint32_t LOST_MS = 800;
const uint8_t EVENT_CONFIRM = 2;
const bool DEBUG = true;
const uint32_t SWEEP_FIRST_MS = 150;
const uint32_t BRAKE_MS = 60;
const uint32_t JUNCTION_IGNORE_MS = 600;
const int32_t STRAFE = 50;
const int32_t STRAIGHT_BIAS = 4;

// ---------- Turn test values: tune these ----------
const char ROOM = 'A';                    // room for AUTO_START
const bool AUTO_START = false;            // true = start a run to ROOM after reset
const uint32_t START_DELAY_MS = 2000;     // AUTO_START: wait this long after reset
const uint32_t START_IGNORE_MS = 1000;    // ignore events while leaving the station mark
const uint32_t EVENT_STOP_MS = 500;       // stop at every event before acting
const uint32_t CROSS_MIN_MS = 150;        // STRAIGHT: drive straight, no corrections, at least this long...
const uint32_t CROSS_MAX_MS = 1000;       // ...until both outer sensors are off the junction tape (3 reads), or this long
const uint8_t CROSS_CLEAR_READS = 3;      // outer sensors clear for this many reads = past the junction
// TURN geometry. MEASURE SENSOR_AHEAD_CM: distance from the centre IR sensor to the robot's turning centre
// (the middle of the four wheels). The robot must drive that far (plus half the junction block) after
// detecting a junction, so it rotates with its centre over the junction and the sensors land on the branch.
const float SENSOR_AHEAD_CM = 14.6;       // measured Dec 8: 145.6 mm from the sensor tip to the turning centre
const float SPEED_CM_S = 28.0;            // measured: station -> J1 (~52 cm) in ~1.85 s
// Dec 9: the old +100 ms (start from standstill) moved the centre ~2.8 cm past the junction, so the
// sensor met the branch ~11 degrees past 90. Start at +0 and calibrate: from the real detection
// position, after ADVANCE the robot's centre should sit over the junction. 20 ms = ~5.6 mm.
const int32_t ADVANCE_EXTRA_MS = 0;      // can be negative
const uint32_t ADVANCE_MS = (uint32_t)((SENSOR_AHEAD_CM + 2.5) * 1000.0 / SPEED_CM_S + ADVANCE_EXTRA_MS); // ~610
const int32_t TURN_SPEED = 110;           // TURN: rotation PWM
const int32_t TURN_SLOW_SPEED = 75;       // TURN: rotation PWM once the outer sensor has seen the new line,
                                          // so the centre sensor creeps onto it instead of sweeping past
                                          // (Dec 9: at full speed the left turn overshot the branch).
                                          // Robot stalls before the line -> raise to 85.
const uint32_t TURN_MIN_MS = 400;         // TURN: ignore the centre sensor this long (leave the main line first)
const uint32_t TURN_TIMEOUT_MS = 3000;    // TURN: give up (FAULT) if no line is found
const uint32_t TURN_BRAKE_MS = 50;        // TURN: counter-rotate this long after finding the line (0 = off).
                                          // Dec 8 logs: every turn kept rotating past the line after the stop
const uint32_t SETTLE_MS = 200;           // TURN: stand still after the turn
const uint32_t POST_TURN_IGNORE_MS = 600; // ignore events this long after a turn
const bool RETURN_TO_STATION = true;      // after arriving: wait, U-turn, drive back to the station
const uint32_t ARRIVE_WAIT_MS = 3000;     // RETURN: wait at the room (stands in for the PIN entry)
const uint32_t UTURN_MIN_MS = 2 * TURN_MIN_MS; // RETURN: ignore the centre sensor this long (~90 degrees)
const uint32_t UTURN_TIMEOUT_MS = 5000;   // RETURN: give up (FAULT) if no line is found
// After the U-turn, events are ignored until the sensors have read the narrow branch line
// (100/010/001) UTURN_LINE_READS times in a row. Right after the rotation the robot can sit at an
// angle across the branch line, which reads 110/111 like a junction (Dec 8: taken as the T, robot drove
// past the main line). The real T block is ~14 cm further on, so the narrow line is always seen first.
const uint8_t UTURN_LINE_READS = 3;
const uint32_t RETURN_ADVANCE_EXTRA_MS = (uint32_t)(7.5 * 1000.0 / SPEED_CM_S); // RETURN: extra advance at the first
                                          // event (T / corner): coming back, the 10 cm block is met ~7.5 cm earlier
                                          // than on the way out (block length vs block width)
const int32_t WHEEL_TEST_SPEED = TURN_SPEED; // W command: PWM for the wheel test

// ---------- Task configuration (same as step 1) ----------
const uint32_t MOTION_PERIOD_MS = 10;
const UBaseType_t MOTION_PRIORITY = 3;
const BaseType_t MOTION_CORE = 1;
const uint32_t MOTION_STACK = 4096;
TaskHandle_t motionTaskHandle;

// #####################################################################
// Route table (count-based)
// #####################################################################
const Action ROUTE_A[] = {ACT_RIGHT, ACT_STOP};                              // J1 right, mark A
const Action ROUTE_B[] = {ACT_STRAIGHT, ACT_LEFT, ACT_STOP};                 // J1, J2 left, mark B
const Action ROUTE_C[] = {ACT_STRAIGHT, ACT_STRAIGHT, ACT_RIGHT, ACT_STOP};  // J1, J2, corner right, mark C
const Action ROUTE_TEST[] = {ACT_STOP};                                      // single turn test: stop at the next event

const Action RETURN_A[] = {ACT_LEFT, ACT_STOP};                              // T left, station
const Action RETURN_B[] = {ACT_RIGHT, ACT_STRAIGHT, ACT_STOP};                // T right, J1, station
const Action RETURN_C[] = {ACT_LEFT, ACT_STRAIGHT, ACT_STRAIGHT, ACT_STOP};  // corner left, J2, J1, station

const char *actionName(Action a) {
  switch (a) {
    case ACT_STRAIGHT: return "STRAIGHT";
    case ACT_RIGHT:    return "TURN_RIGHT";
    case ACT_LEFT:     return "TURN_LEFT";
    default:           return "STOP";
  }
}

// #####################################################################
// Run state (file scope: only motionTask uses it)
// #####################################################################
const char *stateName(RunState s) {
  switch (s) {
    case RS_IDLE:       return "IDLE";
    case RS_FOLLOW:     return "FOLLOW";
    case RS_EVENT_STOP: return "EVENT_STOP";
    case RS_CROSS:      return "CROSS";
    case RS_ADVANCE:    return "ADVANCE";
    case RS_ROTATE:     return "ROTATE";
    case RS_TURN_BRAKE: return "TURN_BRAKE";
    case RS_SETTLE:     return "SETTLE";
    case RS_ARRIVED:    return "ARRIVED";
    case RS_WAIT_ROOM:  return "WAIT_ROOM";
    case RS_HOME:       return "HOME";
    default:            return "FAULT";
  }
}

RunState state = RS_IDLE;
TickType_t stateUntil = 0;      // deadline of the current timed state
TickType_t ignoreUntil = 0;     // ignore 011/110/111 until then

char room = ROOM;
const Action *route = ROUTE_A;
uint8_t routeLen = 2;
uint8_t eventIndex = 0;         // events counted so far on this run
Action pendingAction = ACT_STOP;

int turnDir = 0;                // +1 right, -1 left
TickType_t turnStart = 0;
uint8_t onLineCount = 0;        // consecutive reads with the centre sensor on a line (ROTATE)
uint8_t clearCount = 0;         // consecutive reads with both outer sensors off the tape (CROSS)
TickType_t crossStart = 0;
bool slowing = false;           // ROTATE: outer sensor has confirmed the new line, rotating at TURN_SLOW_SPEED
bool turnStartCleared = false;  // ROTATE (90-degree turns): sensors have read 000 = left the old line/junction
uint8_t outerCount = 0;         // ROTATE: consecutive reads with the outer sensor on a line
bool minChecked = false;        // TURN_MIN_MS just passed: check where the centre sensor is
bool isUTurn = false;           // current rotation is the U-turn at the room
uint32_t turnMinMs = TURN_MIN_MS;
uint32_t turnTimeoutMs = TURN_TIMEOUT_MS;
bool roomRun = false;           // true during a room run (A/B/C), false for single-turn tests
bool returning = false;         // true on the way back to the station
bool lineFirst = false;         // after the U-turn: ignore events until the narrow line is seen
uint8_t lineReads = 0;          // consecutive narrow-line reads (100/010/001) while lineFirst

// Line following memory (same meaning as in step 1)
int lastSteer = 0;
int lastSide = 0;
int slideDir = 0;
TickType_t brakeUntil = 0;
int brakeDir = 0;
int sweepFirst = 1;
TickType_t zeroSince = 0;

// ---------- Helpers ----------
TickType_t now() { return xTaskGetTickCount(); }
bool passed(TickType_t deadline) { return (int32_t)(now() - deadline) >= 0; }

void enterState(RunState s, uint32_t forMs) {
  state = s;
  stateUntil = now() + pdMS_TO_TICKS(forMs);
}

// Drift correction: dir +1 = slide right, -1 = slide left, 0 = straight
void steer(int dir) {
  driveMecanum(BASE_SPEED, dir * STRAFE + STRAIGHT_BIAS, 0);
}

// Forget the line-following memory (after a stop, a crossing or a turn)
void resetFollow(int firstSweep) {
  lastSteer = 0;
  lastSide = 0;
  slideDir = 0;
  brakeDir = 0;
  zeroSince = 0;
  sweepFirst = firstSweep;
}

void startRun(char r) {
  room = r;
  if (r == 'A')      { route = ROUTE_A; routeLen = sizeof(ROUTE_A) / sizeof(ROUTE_A[0]); }
  else if (r == 'B') { route = ROUTE_B; routeLen = sizeof(ROUTE_B) / sizeof(ROUTE_B[0]); }
  else               { route = ROUTE_C; routeLen = sizeof(ROUTE_C) / sizeof(ROUTE_C[0]); }
  eventIndex = 0;
  roomRun = true;
  returning = false;
  lineFirst = false;
  resetFollow(1);
  ignoreUntil = now() + pdMS_TO_TICKS(START_IGNORE_MS);  // leaving the station mark
  state = RS_FOLLOW;
  Serial.printf("=== Run to room %c: %d events ===\r\n", room, routeLen);
}

void startTurn(int dir) {
  turnDir = dir;
  isUTurn = false;
  turnMinMs = TURN_MIN_MS;
  turnTimeoutMs = TURN_TIMEOUT_MS;
  uint32_t advance = ADVANCE_MS;
  if (returning && eventIndex == 1) {
    advance += RETURN_ADVANCE_EXTRA_MS;  // the T / corner on the way back: detected at the far end of the block
  }
  enterState(RS_ADVANCE, advance);
  Serial.printf("Turn %s: advance %lu ms\r\n", dir > 0 ? "RIGHT" : "LEFT", (unsigned long)advance);
}

// U-turn on the spot (no advance): the line the robot came along is found again after ~180 degrees
void startUTurn() {
  turnDir = 1;
  isUTurn = true;
  turnMinMs = UTURN_MIN_MS;
  turnTimeoutMs = UTURN_TIMEOUT_MS;
  state = RS_ROTATE;
  turnStart = now();
  onLineCount = 0;
  slowing = false;
  turnStartCleared = false;
  outerCount = 0;
  minChecked = false;
  Serial.print("U-turn\r\n");
}

// Return route for the current room
void startReturn() {
  if (room == 'A')      { route = RETURN_A; routeLen = sizeof(RETURN_A) / sizeof(RETURN_A[0]); }
  else if (room == 'B') { route = RETURN_B; routeLen = sizeof(RETURN_B) / sizeof(RETURN_B[0]); }
  else                  { route = RETURN_C; routeLen = sizeof(RETURN_C) / sizeof(RETURN_C[0]); }
  eventIndex = 0;
  returning = true;
  Serial.printf("=== Return from room %c: %d events ===\r\n", room, routeLen);
}

// Step 1 line following for one cycle. Returns a confirmed event (EV_NONE otherwise).
// Same logic as lib/Motion, except a confirmed event is returned instead of pausing.
LineEvent followLine(uint8_t p, int sameCount, const char *&action) {
  if (lineFirst) {
    bool narrow = (p == 0b100 || p == 0b010 || p == 0b001);
    lineReads = narrow ? lineReads + 1 : 0;
    if (lineReads >= UTURN_LINE_READS) {
      lineFirst = false;
      Serial.print("On the branch line: events enabled.\r\n");
    }
  }
  bool ignoring = !passed(ignoreUntil) || lineFirst;
  if (p != 0b000) {
    zeroSince = 0;
  }

  switch (p) {
    case 0b001:
      steer(1);
      action = "STEER_RIGHT";
      lastSteer = 1;
      slideDir = 1;
      lastSide = 1;
      break;
    case 0b100:
      steer(-1);
      action = "STEER_LEFT";
      lastSteer = -1;
      slideDir = -1;
      lastSide = -1;
      break;
    case 0b010:
      if (sameCount == 1) {          // just reached the line: counter-slide briefly
        brakeDir = -slideDir;
        brakeUntil = now() + pdMS_TO_TICKS(BRAKE_MS);
      }
      if (BRAKE_MS > 0 && brakeDir != 0 && !passed(brakeUntil)) {
        steer(brakeDir);
        action = "STRAIGHT_BRAKE";
      } else {
        steer(0);
        action = "STRAIGHT";
      }
      slideDir = 0;
      lastSteer = 0;
      break;
    case 0b000:
      if (zeroSince == 0) {
        zeroSince = now();
      }
      if (now() - zeroSince > pdMS_TO_TICKS(LOST_MS)) {
        drive(0, 0);
        action = "LINE_LOST";
        return EV_LINE_LOST;
      } else if (lastSteer != 0) {
        action = "000_KEEP_LAST_STEER";
        steer(lastSteer);
        slideDir = lastSteer;
      } else if (lastSide != 0) {
        action = "000_GAP_SEARCH";
        steer(-lastSide);
        slideDir = -lastSide;
      } else {
        TickType_t inZero = now() - zeroSince;
        int dir = (inZero < pdMS_TO_TICKS(SWEEP_FIRST_MS)) ? sweepFirst
                : (inZero < pdMS_TO_TICKS(3 * SWEEP_FIRST_MS)) ? -sweepFirst : sweepFirst;
        action = (dir > 0) ? "000_SWEEP_RIGHT" : "000_SWEEP_LEFT";
        steer(dir);
        slideDir = dir;
      }
      break;
    case 0b011:
      if (ignoring) {
        steer(0);
        lastSteer = 0;
        action = "BRANCH_RIGHT_IGNORED";
      } else if (sameCount >= EVENT_CONFIRM) {
        drive(0, 0);
        action = "BRANCH_RIGHT";
        return EV_BRANCH_RIGHT;
      } else {
        steer(1);
        lastSteer = 1;
        action = "BRANCH_RIGHT_UNCONFIRMED";
      }
      break;
    case 0b110:
      if (ignoring) {
        steer(0);
        lastSteer = 0;
        action = "BRANCH_LEFT_IGNORED";
      } else if (sameCount >= EVENT_CONFIRM) {
        drive(0, 0);
        action = "BRANCH_LEFT";
        return EV_BRANCH_LEFT;
      } else {
        steer(-1);
        lastSteer = -1;
        action = "BRANCH_LEFT_UNCONFIRMED";
      }
      break;
    case 0b111:
      if (ignoring) {
        steer(0);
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
    default:  // 101: only on junction tape
      steer(0);
      action = "INVALID_STRAIGHT";
      break;
  }
  return EV_NONE;
}

// Wheel test (W): each wheel forward 1 s, then reverse 1 s, one at a time. Blocking: diagnostic only.
// Rotating needs two wheels in REVERSE (left turn: FL + RL, right turn: FR + RR), which line following
// never uses. A wheel that is weak or dead in reverse makes the robot slide sideways instead of turning.
void wheelTest() {
  const Motor wheels[4] = {FL, FR, RL, RR};
  const char *names[4] = {"FL (front-left)", "FR (front-right)", "RL (rear-left)", "RR (rear-right)"};
  drive(0, 0);
  for (int i = 0; i < 4; i++) {
    Serial.printf("Wheel test: %s FORWARD\r\n", names[i]);
    setMotor(wheels[i], WHEEL_TEST_SPEED);
    vTaskDelay(pdMS_TO_TICKS(1000));
    setMotor(wheels[i], 0);
    vTaskDelay(pdMS_TO_TICKS(300));
    Serial.printf("Wheel test: %s REVERSE\r\n", names[i]);
    setMotor(wheels[i], -WHEEL_TEST_SPEED);
    vTaskDelay(pdMS_TO_TICKS(1000));
    setMotor(wheels[i], 0);
    vTaskDelay(pdMS_TO_TICKS(500));
  }
  Serial.print("Wheel test done.\r\n");
}

// Serial commands: A/B/C start a run, R/L turn here, U U-turn here, W wheel test, X stop
void readCommand() {
  while (Serial.available()) {
    char c = toupper(Serial.read());
    if (c == 'A' || c == 'B' || c == 'C') {
      startRun(c);
    } else if (c == 'R' || c == 'L') {
      Serial.print("=== Single turn test ===\r\n");
      route = ROUTE_TEST;  // after the turn: follow, and stop at the next event
      routeLen = 1;
      eventIndex = 0;
      roomRun = false;
      startTurn(c == 'R' ? 1 : -1);
    } else if (c == 'U') {
      Serial.print("=== Single U-turn test ===\r\n");
      route = ROUTE_TEST;
      routeLen = 1;
      eventIndex = 0;
      roomRun = false;
      startUTurn();
    } else if (c == 'W') {
      state = RS_IDLE;
      wheelTest();
    } else if (c == 'X') {
      drive(0, 0);
      state = RS_IDLE;
      Serial.print("Stopped (X).\r\n");
    }
  }
}

// #####################################################################
// Motion task
// #####################################################################
void motionTask(void *param) {
  (void) param;
  const TickType_t period = pdMS_TO_TICKS(MOTION_PERIOD_MS);
  TickType_t lastWake = now();
  TickType_t bootTime = now();
  bool autoStarted = false;
  uint8_t lastPattern = 0b010;
  int sameCount = 0;
  const char *lastAction = "";
  RunState lastState = RS_IDLE;

  while (1) {
    uint8_t p = readPattern();
    if (p == lastPattern) {
      sameCount++;
    } else {
      sameCount = 1;
    }
    const char *action = "";

    readCommand();
    if (AUTO_START && !autoStarted && state == RS_IDLE &&
        (int32_t)(now() - bootTime) >= (int32_t)pdMS_TO_TICKS(START_DELAY_MS)) {
      autoStarted = true;
      startRun(ROOM);
    }

    switch (state) {
      case RS_IDLE:
      case RS_ARRIVED:
      case RS_HOME:
      case RS_FAULT:
        drive(0, 0);
        action = "STOPPED";
        break;

      case RS_FOLLOW: {
        LineEvent ev = followLine(p, sameCount, action);
        if (ev == EV_LINE_LOST) {
          Serial.print("FAULT: line lost. Type A/B/C to start again.\r\n");
          state = RS_FAULT;
        } else if (ev != EV_NONE) {
          eventIndex++;
          pendingAction = (eventIndex <= routeLen) ? route[eventIndex - 1] : ACT_STOP;
          Serial.printf("Event %d: %s (pattern %d%d%d) -> %s\r\n", eventIndex, eventName(ev),
                        (p >> 2) & 1, (p >> 1) & 1, p & 1, actionName(pendingAction));
          if (pendingAction == ACT_STOP) {
            drive(0, 0);
            if (returning) {
              state = RS_HOME;
              Serial.print("HOME: back at the station.\r\n");
            } else if (roomRun && RETURN_TO_STATION) {
              enterState(RS_WAIT_ROOM, ARRIVE_WAIT_MS);
              Serial.printf("ARRIVED at room %c. Measure: sensor bar vs mark centre (NFR-10: within 5 cm). Returning in %lu ms.\r\n",
                            room, (unsigned long)ARRIVE_WAIT_MS);
            } else {
              state = RS_ARRIVED;
              Serial.printf("ARRIVED at room %c. Measure: sensor bar vs mark centre (NFR-10: within 5 cm).\r\n", room);
            }
          } else {
            enterState(RS_EVENT_STOP, EVENT_STOP_MS);
          }
        }
        break;
      }

      case RS_WAIT_ROOM:  // stands in for the PIN entry
        drive(0, 0);
        action = "WAIT_ROOM";
        if (passed(stateUntil)) {
          startReturn();
          startUTurn();
        }
        break;

      case RS_EVENT_STOP:
        drive(0, 0);
        action = "EVENT_STOP";
        if (passed(stateUntil)) {
          if (pendingAction == ACT_STRAIGHT) {
            state = RS_CROSS;
            crossStart = now();
            clearCount = 0;
          } else {
            startTurn(pendingAction == ACT_RIGHT ? 1 : -1);
          }
        }
        break;

      case RS_CROSS: {  // straight across the junction, no corrections (don't follow the branch)
        steer(0);
        action = "CROSS";
        uint32_t elapsed = (now() - crossStart) * portTICK_PERIOD_MS;
        bool outerClear = ((p & 0b101) == 0);  // left and right sensors both off the tape
        clearCount = outerClear ? clearCount + 1 : 0;
        bool done = (elapsed >= CROSS_MIN_MS && clearCount >= CROSS_CLEAR_READS) || elapsed >= CROSS_MAX_MS;
        if (done) {
          Serial.printf("Crossed in %lu ms%s\r\n", (unsigned long)elapsed,
                        clearCount >= CROSS_CLEAR_READS ? "" : " (CROSS_MAX_MS reached: outer sensor still on tape)");
          resetFollow(1);
          ignoreUntil = now() + pdMS_TO_TICKS(JUNCTION_IGNORE_MS);
          state = RS_FOLLOW;
        }
        break;
      }

      case RS_ADVANCE:  // put the robot's centre over the junction
        driveMecanum(BASE_SPEED, STRAIGHT_BIAS, 0);
        action = "ADVANCE";
        if (passed(stateUntil)) {
          state = RS_ROTATE;
          turnStart = now();
          onLineCount = 0;
          slowing = false;
          turnStartCleared = false;
          outerCount = 0;
          minChecked = false;
        }
        break;

      case RS_ROTATE: {
        driveMecanum(0, 0, turnDir * (slowing ? TURN_SLOW_SPEED : TURN_SPEED));
        action = slowing ? "ROTATE_SLOW" : "ROTATE";
        uint32_t elapsed = (now() - turnStart) * portTICK_PERIOD_MS;
        bool centreOn = (p >> 1) & 1;
        // Outer sensor = the one on the side we turn to (L for a left turn, R for a right turn / U-turn):
        // it reaches the new line just before the centre sensor does.
        bool outerOn = (turnDir > 0) ? (p & 1) : ((p >> 2) & 1);
        // 90-degree turns: the new branch only counts after the sensors have left the old line (000)
        if (!isUTurn && !turnStartCleared && p == 0b000) {
          turnStartCleared = true;
          Serial.printf("Left the junction at %lu ms\r\n", (unsigned long)elapsed);
        }
        if (elapsed >= turnTimeoutMs) {
          drive(0, 0);
          state = RS_FAULT;
          Serial.printf("FAULT: no line found after %lu ms of rotation (check %s).\r\n",
                        (unsigned long)elapsed, isUTurn ? "UTURN_MIN_MS / UTURN_TIMEOUT_MS" : "TURN_MIN_MS / TURN_TIMEOUT_MS");
        } else if (elapsed >= turnMinMs) {
          if (!minChecked) {
            minChecked = true;
            if (centreOn) {
              Serial.printf("WARNING: centre sensor already on a line when %s ended (see tuning notes).\r\n",
                            isUTurn ? "UTURN_MIN_MS" : "TURN_MIN_MS");
            }
          }
          // Order required: outer sensor on the new line (2 reads) -> centre sensor on it (2 reads).
          // The centre sensor alone can no longer end the turn (Dec 9: "done in 410 ms" on the old line).
          bool canDetectBranch = isUTurn || turnStartCleared;
          if (canDetectBranch && outerOn) {
            if (outerCount < 2) outerCount++;
          } else {
            outerCount = 0;
          }
          if (!slowing && outerCount >= 2) {
            slowing = true;
            Serial.printf("Outer sensor confirmed at %lu ms: slowing to %d\r\n",
                          (unsigned long)elapsed, (int)TURN_SLOW_SPEED);
          }
          onLineCount = (slowing && centreOn) ? onLineCount + 1 : 0;
          if (onLineCount >= 2) {
            if (isUTurn) {
              Serial.printf("U-turn done in %lu ms\r\n", (unsigned long)elapsed);
            } else {
              Serial.printf("Turn %s done in %lu ms\r\n", turnDir > 0 ? "RIGHT" : "LEFT", (unsigned long)elapsed);
            }
            if (TURN_BRAKE_MS > 0) {
              enterState(RS_TURN_BRAKE, TURN_BRAKE_MS);
            } else {
              drive(0, 0);
              enterState(RS_SETTLE, SETTLE_MS);
            }
          }
        }
        break;
      }

      case RS_TURN_BRAKE:  // short counter-rotation to stop on the line (at the speed we were turning)
        driveMecanum(0, 0, -turnDir * (slowing ? TURN_SLOW_SPEED : TURN_SPEED));
        action = "TURN_BRAKE";
        if (passed(stateUntil)) {
          drive(0, 0);
          enterState(RS_SETTLE, SETTLE_MS);
        }
        break;

      case RS_SETTLE:
        drive(0, 0);
        action = "SETTLE";
        if (passed(stateUntil)) {
          resetFollow(-turnDir);  // if the line is not under a sensor, the turn most likely overshot
          if (isUTurn) {
            lineFirst = true;     // ignore events until the narrow branch line is under the sensors
            lineReads = 0;
            ignoreUntil = now();
          } else {
            ignoreUntil = now() + pdMS_TO_TICKS(POST_TURN_IGNORE_MS);
          }
          state = RS_FOLLOW;
        }
        break;
    }

    // Debug: one line when the pattern, the action or the state changes
    if (DEBUG && (p != lastPattern || strcmp(action, lastAction) != 0 || state != lastState)) {
      Serial.printf("t=%lu [%s] p=%d%d%d n=%d -> %s FL=%d FR=%d RL=%d RR=%d\r\n",
                    (unsigned long)now(), stateName(state),
                    (p >> 2) & 1, (p >> 1) & 1, p & 1, sameCount, action, cmdFL, cmdFR, cmdRL, cmdRR);
      lastAction = action;
      lastState = state;
    }

    lastPattern = p;
    vTaskDelayUntil(&lastWake, period);
  }
}

// #####################################################################
// Setup / loop
// #####################################################################
void setup() {
  drive(0, 0);  // every motor pin LOW first (GPIO 12 must not float high after boot)
  Serial.begin(115200);
  lineSensorBegin();

  Serial.print("Step 4 turn test (ESP32 DevKit V1)\r\n");
  Serial.printf("Step 1 (frozen): BASE_SPEED=%d STRAFE=%d STRAIGHT_BIAS=%d BRAKE_MS=%lu EVENT_CONFIRM=%d LOST_MS=%lu\r\n",
                (int)BASE_SPEED, (int)STRAFE, (int)STRAIGHT_BIAS, (unsigned long)BRAKE_MS,
                EVENT_CONFIRM, (unsigned long)LOST_MS);
  Serial.printf("Turn: ADVANCE_MS=%lu TURN_SPEED=%d TURN_MIN_MS=%lu TURN_BRAKE_MS=%lu CROSS_MIN/MAX_MS=%lu/%lu EVENT_STOP_MS=%lu\r\n",
                (unsigned long)ADVANCE_MS, (int)TURN_SPEED, (unsigned long)TURN_MIN_MS,
                (unsigned long)TURN_BRAKE_MS, (unsigned long)CROSS_MIN_MS, (unsigned long)CROSS_MAX_MS,
                (unsigned long)EVENT_STOP_MS);
  Serial.printf("Return: RETURN_TO_STATION=%d ARRIVE_WAIT_MS=%lu UTURN_MIN_MS=%lu\r\n",
                RETURN_TO_STATION, (unsigned long)ARRIVE_WAIT_MS, (unsigned long)UTURN_MIN_MS);
  Serial.print("Commands: A/B/C = run to room, R/L = turn here, U = U-turn here, W = wheel test, X = stop\r\n");

  xTaskCreatePinnedToCore(motionTask, "Motion", MOTION_STACK, NULL,
                          MOTION_PRIORITY, &motionTaskHandle, MOTION_CORE);
}

void loop() {
  vTaskDelete(NULL);
}
