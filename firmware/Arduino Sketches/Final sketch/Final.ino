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
//                     until the centre sensor finds the branch, settle, ACQUIRE (creep forward steering by
//                     rotation to fix the heading, Dec 11), follow again
//       STOP       -> stop on the room mark (ARRIVED)
//   - Return trip (RETURN_TO_STATION = true; DROPPED Dec 11, now false: future work): wait ARRIVE_WAIT_MS at the room, U-turn on the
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
// Commands: from the website (HTTP, see "Web API" below) or the Serial Monitor (115200, type a letter + Enter):
//   A / B / C -> start a run to that room (put the robot on the station mark first)
//   F         -> line following only: follow from here, stop at the first junction/mark
//   R / L     -> turn right / left HERE (put the robot on a junction): tests one turn alone
//   U         -> U-turn HERE (put the robot on a room mark): tests the U-turn alone
//   W         -> wheel test: each wheel forward 1 s, then reverse 1 s (wheels off the ground, then on it)
//   D         -> debug log on/off (the per-cycle lines)
//   P / Q     -> pause / resume (website stop / resume)     K -> cancel (website cancel)
//   O         -> unlock (website unlock, simulated)
//   X         -> stop
//
// Web API (Dec 10): matches Talal's website (Website/config.php, bridge.php, tools/fake_robot.php).
// The ESP32 is a Wi-Fi access point: SSID "Mecanum_Robot", password "12345678", address 192.168.4.1.
//   POST /cmd  body {"type":"dispatch","room":"B","pin":"2222"}  -> {"ok":true} or {"ok":false,"error":"BUSY"}
//        types: dispatch (start a run to room A/B/C), stop (pause in place), resume, cancel, unlock
//   GET  /status -> {"state":"DELIVERING","room":"B","lastJunction":1,"battery":null,"locked":true,
//                    "item":true,"obstacle":false,"alerts":[...],"events":[...]}
//        state = IDLE / DELIVERING / ARRIVED / RETURNING / FAULT. events and alerts are sent ONCE (the
//        bridge stores them); /status?peek=1 shows the state without taking them (used by the test page).
//   GET  /log, /log?since=N -> full Serial output (first line of the since-version: "next=M")
//   GET  /cmd?c=A           -> any command letter (test page / quick tests)
//   GET  /drive?f=&s=&t=    -> joystick: forward / slide right / rotate clockwise PWM (Dec 11). A non-zero
//                              value switches to manual drive; no update for 400 ms -> motors stop. X ends it.
//   GET  /reset             -> stop the motors and restart the ESP32 (same as the EN button)
//   GET  /                  -> built-in test page (buttons + status + live log)
// What this TEST sketch does NOT have yet: PIN keypad, latch, item sensor, battery, ultrasonic.
//   "locked" and "item" are simulated so the website flow works: dispatch = locked + item inside,
//   arriving at the room = item delivered (no PIN), unlock = unlocked. battery is null, obstacle false.
//   The website's heartbeat rule (FR-38) is not implemented here.
// Website "stop" pauses the robot where it is; "resume" continues the same run. After a FAULT (line
// lost / turn failed), put the robot back on the line and press Resume: it follows on from there.
// "cancel" while driving to the room: the robot still drives to the room (the return route only works
// from there), then returns at once with the item (website marks the delivery Failed).
// Commands from the web go through a queue into the Motion task (no shared-state races).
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
//   - Partition scheme: default is fine (Wi-Fi only, no Bluetooth).
//   - GPIO 12 must be LOW at boot and GPIO 2 LOW while uploading (motor pins):
//     upload with the wheels off the ground.
// =====================================================================
#include <Arduino.h>
#include <string.h>  // strcmp for the debug print
#include <ctype.h>   // toupper for serial commands
#include <stdarg.h>  // logPrintf
#include <WiFi.h>
#include <WebServer.h>

// #####################################################################
// Web commands + log (Dec 10)
// #####################################################################
const char *AP_SSID = "Mecanum_Robot";
const char *AP_PASSWORD = "12345678";
WebServer server(80);
QueueHandle_t cmdQueue = NULL;            // web task -> Motion task, one char per command

// Log ring buffer: everything printed is copied here so /log can return it.
// logHead counts every byte ever written; byte i lives at logBuf[i % LOG_BUF_BYTES].
const size_t LOG_BUF_BYTES = 32768;   // Dec 11: was 12288 (runs got overwritten)
char logBuf[LOG_BUF_BYTES];
uint32_t logHead = 0;
portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;  // Motion task (core 1) writes, web task (core 0) reads

// Website-facing state. Written by the Motion task only; the web task reads it.
volatile bool paused = false;       // website "stop": hold position, timers frozen
TickType_t pausedAt = 0;
volatile bool locked = true;        // SIMULATED (no latch in this sketch)
volatile bool itemInside = false;   // SIMULATED (no item sensor in this sketch)
volatile bool cancelled = false;    // website "cancel" during the outbound trip

// Events / alerts for the website, taken by GET /status (sent once each)
const int WEB_EVENTS = 16;
const int WEB_ALERTS = 8;
char webEvents[WEB_EVENTS][80];
int webEventCount = 0;
char alertCodes[WEB_ALERTS][24];
char alertDetails[WEB_ALERTS][80];
int webAlertCount = 0;
portMUX_TYPE webMux = portMUX_INITIALIZER_UNLOCKED;

// Manual drive (joystick on the test page, Dec 11). Web task writes, Motion task reads.
const int MANUAL_MAX_PWM = 200;           // cap on each joystick axis
const uint32_t MANUAL_TIMEOUT_MS = 400;   // no /drive update for this long -> motors stop (Wi-Fi drop safety)
int manualF = 0, manualS = 0, manualT = 0;
uint32_t manualAt = 0;
portMUX_TYPE manualMux = portMUX_INITIALIZER_UNLOCKED;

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
                          RS_TURN_BRAKE, RS_SETTLE, RS_ARRIVED, RS_WAIT_ROOM, RS_HOME, RS_MANUAL, RS_ACQUIRE, RS_FAULT };

// #####################################################################
// Logging (USB Serial + web log buffer). Functions go after the Types section (see note above).
// #####################################################################
void logWrite(const char *s, size_t n) {
  Serial.write((const uint8_t *)s, n);
  portENTER_CRITICAL(&logMux);
  for (size_t i = 0; i < n; i++) {
    logBuf[(logHead + i) % LOG_BUF_BYTES] = s[i];
  }
  logHead += n;
  portEXIT_CRITICAL(&logMux);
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

// Queue a message for the website's event log (also printed to Serial)
void webEvent(const char *fmt, ...) {
  char buf[80];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  logPrintf("[website event] %s\r\n", buf);
  portENTER_CRITICAL(&webMux);
  if (webEventCount == WEB_EVENTS) {   // full: drop the oldest
    memmove(webEvents[0], webEvents[1], sizeof(webEvents[0]) * (WEB_EVENTS - 1));
    webEventCount--;
  }
  strncpy(webEvents[webEventCount], buf, sizeof(webEvents[0]) - 1);
  webEvents[webEventCount][sizeof(webEvents[0]) - 1] = 0;
  webEventCount++;
  portEXIT_CRITICAL(&webMux);
}

// Queue an alert for the website's alerts page (also printed to Serial)
void webAlert(const char *code, const char *detail) {
  logPrintf("[website alert] %s: %s\r\n", code, detail);
  portENTER_CRITICAL(&webMux);
  if (webAlertCount == WEB_ALERTS) {
    memmove(alertCodes[0], alertCodes[1], sizeof(alertCodes[0]) * (WEB_ALERTS - 1));
    memmove(alertDetails[0], alertDetails[1], sizeof(alertDetails[0]) * (WEB_ALERTS - 1));
    webAlertCount--;
  }
  strncpy(alertCodes[webAlertCount], code, sizeof(alertCodes[0]) - 1);
  alertCodes[webAlertCount][sizeof(alertCodes[0]) - 1] = 0;
  strncpy(alertDetails[webAlertCount], detail, sizeof(alertDetails[0]) - 1);
  alertDetails[webAlertCount][sizeof(alertDetails[0]) - 1] = 0;
  webAlertCount++;
  portEXIT_CRITICAL(&webMux);
}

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

// Dec 10 W test (wheels lifted): FL and RR spin visibly SLOWER than FR and RL, forward and reverse.
// FL + RR are the motors from one supplier, FR + RL from the other (Dec 9). On a mecanum robot a slow
// FL+RR pair makes it slide LEFT when driving straight (that is the drift STRAIGHT_BIAS = 4 was
// cancelling), and it makes the slide-RIGHT correction weak (slow to recover from 001).
// PWM on FL and RR (both directions) is multiplied by this. Tune with W, then F runs:
//   W: FL/RR should now look as fast as FR/RL.   F: drifts left -> 1.25, drifts right -> 1.05.
// 1.0 = off. (Replaces STIFF_FWD_GAIN, which boosted FR/RL: the wrong pair.)
const float SLOW_PAIR_GAIN = 1.35;   // Dec 10: 1.15 too weak (7.8 ohm vs 4.1 ohm motors)

// Lowest PWM sent to a turning wheel. Dec 10: tried 80, but it weakened the line-following
// correction (the slow pair of wheels must drop to 54 for a strong slide), so the robot could not
// get back to the line. 0 = off: the frozen Dec 5 behaviour.
const int MIN_PWM = 0;

void initMotorPins() {
  const uint8_t pins[8] = {FL.fwd, FL.rev, FR.fwd, FR.rev, RL.fwd, RL.rev, RR.fwd, RR.rev};
  for (int i = 0; i < 8; i++) {
    pinMode(pins[i], OUTPUT);
    digitalWrite(pins[i], LOW);
  }
}

void setMotor(Motor m, int speed) {
  if (m.fwd == FL.fwd || m.fwd == RR.fwd) {
    speed = (int)(speed * SLOW_PAIR_GAIN);
  }
  if (speed < 0 && m.fwd == RL.fwd) {
    speed = (int)(speed * RL_REVERSE_GAIN);
  }
  if (speed != 0 && abs(speed) < MIN_PWM) {
    speed = (speed > 0) ? MIN_PWM : -MIN_PWM;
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
// ---------- Step 1 values: frozen Dec 5 (tape on the floor); STRAFE retuned Dec 10 for the banner ----------
const int32_t BASE_SPEED = 100;
const uint32_t LOST_MS = 800;
const uint8_t EVENT_CONFIRM = 2;
bool debugOn = true;                    // D command toggles the per-cycle debug log (was const DEBUG)
const uint32_t SWEEP_FIRST_MS = 150;
const uint32_t BRAKE_MS = 60;
const uint32_t JUNCTION_IGNORE_MS = 600;
// Dec 10 (banner): was 50. With 50 the robot wandered up to a sensor-width beside the line; when it
// crossed J1 on the left side, J1 read as 001 (looks like drift) and was missed. 65 = faster return.
// Wobbles side to side quickly (STEER_LEFT/STEER_RIGHT alternating) -> 58.
const int32_t STRAFE = 50;            // Dec 10 baseline = Dec 5 value (65 zig-zagged more)
// Dec 10: line following only SLID sideways, it never rotated, so the robot's heading drifted and
// it reached junctions tilted. If the line keeps moving to one side, the robot is pointing the other
// way: steering now also rotates a little TOWARD the line, which straightens the heading.
// Still tilted at junctions -> 25.  Zig-zags / overshoots the line more than before -> 8.  0 = off.
const int32_t YAW_CORR = 15;          // Dec 10: on, because the right slide stayed weak even with the gain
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
const uint32_t ADVANCE_MS = (uint32_t)((SENSOR_AHEAD_CM + 2.5) * 1000.0 / SPEED_CM_S + ADVANCE_EXTRA_MS); // ~518 (was ~610)
const int32_t TURN_SPEED = 110;           // TURN: rotation PWM
const int32_t TURN_SLOW_SPEED = 75;       // TURN: rotation PWM once the outer sensor has seen the new line,
                                          // so the centre sensor creeps onto it instead of sweeping past
                                          // (Dec 9: at full speed the left turn overshot the branch).
                                          // Robot stalls before the line -> raise to 85.
// Dec 11: was 400. A 90-degree turn at TURN_SPEED takes ~800 ms; 550 = ~60-65 degrees fast and blind, then the rest at
// TURN_SLOW_SPEED looking for 010. Logs "Searching ... at N ms" then "done in M ms": if M - N is long (> ~600 ms),
// raise to 600-650. If the centre sensor is already past the line when the search starts (overshoot), lower to 500.
const uint32_t TURN_MIN_MS = 550;         // TURN: rotate fast and ignore the sensors this long
const uint32_t TURN_TIMEOUT_MS = 3000;    // TURN: give up (FAULT) if no line is found
const uint32_t TURN_BRAKE_MS = 50;        // TURN: counter-rotate this long after finding the line (0 = off).
                                          // Dec 8 logs: every turn kept rotating past the line after the stop
const uint32_t SETTLE_MS = 200;           // TURN: stand still after the turn
const uint32_t POST_TURN_IGNORE_MS = 600; // unused since Dec 11 (ACQUIRE replaced it: see ACQ_EXIT_IGNORE_MS)
// Dec 11: return trip DROPPED (future work: needs heading sensing, e.g. an IMU, for reliable U-turns and turns).
// The robot stops on the room mark (ARRIVED); drive it back with the joystick, then X (or a new run once idle).
const bool RETURN_TO_STATION = false;     // true = after arriving: wait, U-turn, drive back to the station (untested)

// ---------- Acquire phase after every turn (Dec 11) ----------
// The turn ends when the centre sensor reads 010, but that says nothing about the heading: the robot could be
// 10-20 degrees off, and line following (mostly sideways sliding) can't fix a heading. ACQUIRE creeps forward and
// steers by ROTATING toward the line (sensors are 14.6 cm ahead of the turning centre: ~2.5 mm per degree), which
// fixes the heading, then hands over to normal line following.
const int32_t ACQ_SPEED = 70;            // forward PWM while acquiring (slower than BASE_SPEED)
const int32_t ACQ_YAW = 45;              // rotation PWM added on 001/100 (half on 011/110). Robot zig-zags -> 35. Too weak -> 55
const int32_t ACQ_SEARCH_YAW = 75;       // 000: rotate in place toward the side the line was last seen (stalls -> 85)
const uint32_t ACQ_MIN_MS = 600;         // acquire at least this long...
const uint8_t ACQ_STABLE_READS = 20;      // ...and until the centre sensor alone (010) for this many reads in a row
const uint32_t ACQ_MAX_MS = 2500;        // then follow anyway
const uint32_t ACQ_FLIP_MS = 400;        // 000 search: after this long rotate the other way
const uint32_t ACQ_LOST_MS = 1400;       // 000 search: give up (LINE_LOST fault)
const uint32_t ACQ_EXIT_IGNORE_MS = 200; // ignore junction events this long after ACQUIRE ends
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
    case RS_MANUAL:     return "MANUAL";
    case RS_ACQUIRE:    return "ACQUIRE";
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
TickType_t acqStart = 0;        // ACQUIRE: start time
TickType_t acqZeroSince = 0;    // ACQUIRE: start of the current 000 stretch (0 = line seen)
int acqSide = 0;                // ACQUIRE: side the line was last seen (+1 right, -1 left)
uint8_t acqStable = 0;          // ACQUIRE: consecutive 010 reads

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
  driveMecanum(BASE_SPEED, dir * STRAFE + STRAIGHT_BIAS, dir * YAW_CORR);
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
  logPrintf("=== Run to room %c: %d events ===\r\n", room, routeLen);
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
  logPrintf("Turn %s: advance %lu ms\r\n", dir > 0 ? "RIGHT" : "LEFT", (unsigned long)advance);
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
  logPrint("U-turn\r\n");
}

// Return route for the current room
void startReturn() {
  if (room == 'A')      { route = RETURN_A; routeLen = sizeof(RETURN_A) / sizeof(RETURN_A[0]); }
  else if (room == 'B') { route = RETURN_B; routeLen = sizeof(RETURN_B) / sizeof(RETURN_B[0]); }
  else                  { route = RETURN_C; routeLen = sizeof(RETURN_C) / sizeof(RETURN_C[0]); }
  eventIndex = 0;
  returning = true;
  logPrintf("=== Return from room %c: %d events ===\r\n", room, routeLen);
  webEvent("Returning to station");
}

// Step 1 line following for one cycle. Returns a confirmed event (EV_NONE otherwise).
// Same logic as lib/Motion, except a confirmed event is returned instead of pausing.
LineEvent followLine(uint8_t p, int sameCount, const char *&action) {
  if (lineFirst) {
    bool narrow = (p == 0b100 || p == 0b010 || p == 0b001);
    lineReads = narrow ? lineReads + 1 : 0;
    if (lineReads >= UTURN_LINE_READS) {
      lineFirst = false;
      logPrint("On the branch line: events enabled.\r\n");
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

// Commands (USB Serial or website): A/B/C start a run, F follow only, R/L turn here,
// U U-turn here, W wheel test, D debug log on/off, X stop, M manual drive (sent by the joystick). Enter/newlines are ignored.
void handleCommand(char c) {
  c = toupper(c);
  {
    if (c == 'A' || c == 'B' || c == 'C') {
      paused = false;
      cancelled = false;
      locked = true;       // simulated: door closed and locked for the trip
      itemInside = true;   // simulated: item loaded
      startRun(c);
      webEvent("Departed for room %c", c);
    } else if (c == 'R' || c == 'L') {
      logPrint("=== Single turn test ===\r\n");
      route = ROUTE_TEST;  // after the turn: follow, and stop at the next event
      routeLen = 1;
      eventIndex = 0;
      roomRun = false;
      startTurn(c == 'R' ? 1 : -1);
    } else if (c == 'F') {
      // Line-following test only: follow from here, stop at the first confirmed event (011/110/111)
      logPrint("=== Line follow test: stops at the first junction/mark ===\r\n");
      route = ROUTE_TEST;
      routeLen = 1;
      eventIndex = 0;
      roomRun = false;
      returning = false;
      lineFirst = false;
      resetFollow(1);
      ignoreUntil = now() + pdMS_TO_TICKS(START_IGNORE_MS);
      state = RS_FOLLOW;
    } else if (c == 'U') {
      logPrint("=== Single U-turn test ===\r\n");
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
      logPrint("Stopped (X).\r\n");
    } else if (c == 'D') {
      debugOn = !debugOn;
      logPrintf("Debug log %s\r\n", debugOn ? "ON" : "OFF");
    } else if (c == 'P') {           // website "stop": hold here, resume continues the same run
      if (!paused) {
        paused = true;
        pausedAt = now();
        drive(0, 0);
        webEvent("Stopped by administrator");
      }
    } else if (c == 'Q') {           // website "resume"
      if (paused) {
        TickType_t d = now() - pausedAt;  // shift every running timer by the pause length
        stateUntil += d;
        ignoreUntil += d;
        turnStart += d;
        crossStart += d;
        acqStart += d;
        if (acqZeroSince != 0) acqZeroSince += d;
        brakeUntil += d;
        if (zeroSince != 0) zeroSince += d;
        paused = false;
        webEvent("Resumed by administrator");
      } else if (state == RS_FAULT) {    // robot put back on the line by hand: follow on from here
        resetFollow(1);
        ignoreUntil = now() + pdMS_TO_TICKS(JUNCTION_IGNORE_MS);
        state = RS_FOLLOW;
        webEvent("Resumed after fault (event count kept: %d)", eventIndex);
      }
    } else if (c == 'K') {           // website "cancel"
      if (state == RS_IDLE || state == RS_HOME) {
        locked = true;
        webEvent("Dispatch cancelled");
      } else if (roomRun && !returning && !cancelled) {
        cancelled = true;
        if (!RETURN_TO_STATION) {      // no return trip: stop where it is
          drive(0, 0);
          paused = false;
          state = RS_IDLE;
          webEvent("Delivery cancelled: robot stopped (bring it back with the joystick)");
        } else {
          if (state == RS_WAIT_ROOM) stateUntil = now();  // at the room: return now
          webEvent("Delivery cancelled: returning from room %c with the item", room);
        }
      }
    } else if (c == 'M') {           // joystick moved: manual drive (takes over from any run)
      if (state != RS_MANUAL) {
        paused = false;
        roomRun = false;
        returning = false;
        state = RS_MANUAL;
        logPrint("=== Manual drive (joystick). X = stop ===\r\n");
      }
    } else if (c == 'O') {           // website "unlock" (simulated)
      locked = false;
      webEvent("Compartment unlocked");
    }
  }
}

void readCommand() {
  while (Serial.available()) handleCommand((char)Serial.read());
  char c;
  while (cmdQueue != NULL && xQueueReceive(cmdQueue, &c, 0) == pdTRUE) {
    logPrintf("[web] command %c\r\n", c);
    handleCommand(c);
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

    if (paused) {                      // website "stop": hold position, state machine frozen
      drive(0, 0);
      action = "PAUSED";
    } else switch (state) {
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
          logPrint("FAULT: line lost. Put it back on the line and Resume, or type A/B/C to start again.\r\n");
          state = RS_FAULT;
          webAlert("LINE_LOST", "No line for 800 ms. Put the robot back on the line, then Resume.");
        } else if (ev != EV_NONE) {
          eventIndex++;
          pendingAction = (eventIndex <= routeLen) ? route[eventIndex - 1] : ACT_STOP;
          logPrintf("Event %d: %s (pattern %d%d%d) -> %s\r\n", eventIndex, eventName(ev),
                        (p >> 2) & 1, (p >> 1) & 1, p & 1, actionName(pendingAction));
          if (pendingAction != ACT_STOP && roomRun) {
            webEvent("Junction %d: %s", eventIndex, actionName(pendingAction));
          }
          if (pendingAction == ACT_STOP) {
            drive(0, 0);
            if (returning) {
              state = RS_HOME;
              logPrint("HOME: back at the station.\r\n");
              webEvent("Back at station");
            } else if (roomRun && RETURN_TO_STATION) {
              enterState(RS_WAIT_ROOM, cancelled ? 0 : ARRIVE_WAIT_MS);
              webEvent("Arrived at room %c", room);
              logPrintf("ARRIVED at room %c. Measure: sensor bar vs mark centre (NFR-10: within 5 cm). Returning in %lu ms.\r\n",
                            room, (unsigned long)ARRIVE_WAIT_MS);
            } else {
              state = RS_ARRIVED;
              if (roomRun) {
                webEvent("Arrived at room %c", room);
                itemInside = false;  // simulated: no PIN keypad in this sketch
                webEvent("Delivery successful, room %c (simulated, no PIN)", room);
              }
              logPrintf("ARRIVED at room %c. Measure: sensor bar vs mark centre (NFR-10: within 5 cm).\r\n", room);
            }
          } else {
            enterState(RS_EVENT_STOP, EVENT_STOP_MS);
          }
        }
        break;
      }

      case RS_MANUAL: {   // joystick: forward / sideways / turn from the test page
        int f, s, t;
        uint32_t at;
        portENTER_CRITICAL(&manualMux);
        f = manualF; s = manualS; t = manualT; at = manualAt;
        portEXIT_CRITICAL(&manualMux);
        if (millis() - at > MANUAL_TIMEOUT_MS) {
          drive(0, 0);
          action = "MANUAL_TIMEOUT";
        } else {
          driveMecanum(f, s, t);
          action = (f || s || t) ? "MANUAL" : "MANUAL_IDLE";
        }
        break;
      }

      case RS_WAIT_ROOM:  // stands in for the PIN entry
        drive(0, 0);
        action = "WAIT_ROOM";
        if (passed(stateUntil)) {
          if (!cancelled) {
            itemInside = false;  // simulated: no PIN keypad in this sketch, the wait stands in for it
            webEvent("Delivery successful, room %c (simulated, no PIN)", room);
          }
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
          logPrintf("Crossed in %lu ms%s\r\n", (unsigned long)elapsed,
                        clearCount >= CROSS_CLEAR_READS ? "" : " (CROSS_MAX_MS reached: outer sensor still on tape)");
          resetFollow(1);
          ignoreUntil = now() + pdMS_TO_TICKS(JUNCTION_IGNORE_MS);
          state = RS_FOLLOW;
        }
        break;
      }

      case RS_ADVANCE: {  // put the robot's centre over the junction
        // Dec 11: was blind (straight); the robot drifted off the line (000) and rotated off-centre, so the
        // sensors landed on the junction block. Now it slides back toward the main line on 001/100 (same
        // forward speed, so the advance distance is unchanged); anything else (block, line end) = straight.
        int dir = (p == 0b001) ? 1 : (p == 0b100) ? -1 : 0;
        steer(dir);
        action = (dir == 0) ? "ADVANCE" : (dir > 0 ? "ADVANCE_RIGHT" : "ADVANCE_LEFT");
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
      }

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
          logPrintf("Left the junction at %lu ms\r\n", (unsigned long)elapsed);
        }
        if (elapsed >= turnTimeoutMs) {
          drive(0, 0);
          state = RS_FAULT;
          webAlert("TURN_FAILED", isUTurn ? "U-turn found no line. Put the robot on the line, then Resume."
                                          : "Turn found no line. Put the robot on the line, then Resume.");
          logPrintf("FAULT: no line found after %lu ms of rotation (check %s).\r\n",
                        (unsigned long)elapsed, isUTurn ? "UTURN_MIN_MS / UTURN_TIMEOUT_MS" : "TURN_MIN_MS / TURN_TIMEOUT_MS");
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
          (void)outerOn;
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
          // -> ACQUIRE (Dec 11). Best first guess for a lost line: the turn overshot, so it is behind the turn.
          acqStart = now();
          acqZeroSince = 0;
          acqSide = -turnDir;
          acqStable = 0;
          state = RS_ACQUIRE;
        }
        break;

      case RS_ACQUIRE: {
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
            state = RS_FAULT;
            logPrint("FAULT: line not found after the turn (ACQUIRE). Put it back on the line and Resume.\r\n");
            webAlert("LINE_LOST", "Line not found after a turn. Put the robot back on the line, then Resume.");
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
          state = RS_FOLLOW;
        }
        break;
      }
    }

    // Debug: one line when the pattern, the action or the state changes
    // Manual drive: no line per pattern change (it flooded the log buffer, Dec 11)
    bool patternChanged = (p != lastPattern) && state != RS_MANUAL;
    if (debugOn && (patternChanged || strcmp(action, lastAction) != 0 || state != lastState)) {
      logPrintf("t=%lu [%s] p=%d%d%d n=%d -> %s FL=%d FR=%d RL=%d RR=%d\r\n",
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
// Web server (core 0). Handlers only READ run state or QUEUE commands: the Motion task owns the state.
// #####################################################################
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Robot test</title>
<style>
  body { font-family: Arial, sans-serif; background: #121212; color: #eee; margin: 10px; }
  .row { display: flex; flex-wrap: wrap; gap: 8px; margin-bottom: 8px; }
  button { flex: 1; min-width: 60px; padding: 14px 6px; font-size: 18px; font-weight: bold; border: none; border-radius: 8px; color: #fff; background: #37474f; }
  .run { background: #2e7d32; } .test { background: #1565c0; } .stop { background: #c62828; font-size: 22px; }
  #st { background: #1e1e1e; padding: 8px; border-radius: 8px; font-size: 14px; margin-bottom: 8px; }
  .joy { display: flex; justify-content: space-around; align-items: center; margin-bottom: 8px; }
  .stick { position: relative; width: 150px; height: 150px; border-radius: 50%; background: #263238; touch-action: none; user-select: none; }
  .knob { position: absolute; width: 56px; height: 56px; margin: -28px 0 0 -28px; left: 50%; top: 50%; border-radius: 50%; background: #90a4ae; pointer-events: none; }
  .lbl { text-align: center; font-size: 12px; color: #aaa; }
  #log { background: #000; color: #9f9; font-size: 11px; height: 55vh; overflow-y: scroll; white-space: pre-wrap; padding: 6px; border-radius: 8px; margin: 0; }
</style>
</head>
<body>
  <div class="row"><button class="stop" onclick="c('X')">STOP (X)</button></div>
  <div class="row">
    <button onclick="c('P')">Pause</button><button onclick="c('Q')">Resume</button>
    <button onclick="c('K')">Cancel</button><button onclick="c('O')">Unlock</button>
  </div>
  <div class="row">
    <button class="run" onclick="c('A')">A</button><button class="run" onclick="c('B')">B</button>
    <button class="run" onclick="c('C')">C</button><button class="test" onclick="c('F')">F</button>
  </div>
  <div class="row">
    <button class="test" onclick="c('L')">L</button><button class="test" onclick="c('R')">R</button>
    <button class="test" onclick="c('U')">U</button><button onclick="c('W')">W</button>
    <button onclick="c('D')">D</button><button onclick="clr()">Clear</button><button onclick="save()">Save</button>
    <button onclick="if (confirm('Restart the robot?')) { fetch('/reset').catch(() => {}); since = 0; clr(); }">Reset</button>
  </div>
  <div class="joy">
    <div><div class="stick" id="mv"><div class="knob"></div></div><div class="lbl">move (W A S D)</div></div>
    <div class="lbl">speed <span id="spv">110</span><br><input type="range" id="spd" min="60" max="200" value="110"></div>
    <div><div class="stick" id="rt"><div class="knob"></div></div><div class="lbl">rotate (Q E)</div></div>
  </div>
  <div id="st">connecting...</div>
  <pre id="log"></pre>
<script>
let since = 0;
const logEl = document.getElementById('log'), st = document.getElementById('st');
function c(x) { fetch('/cmd?c=' + x).catch(() => {}); }
function clr() { logEl.textContent = ''; }
function save() {  // download everything this page has received (more than the robot's buffer keeps)
  const a = document.createElement('a');
  a.href = URL.createObjectURL(new Blob([logEl.textContent], { type: 'text/plain' }));
  a.download = 'robot-log-' + new Date().toISOString().slice(11, 19).replace(/:/g, '') + '.txt';
  a.click();
}
async function poll() {
  try {
    const s = await (await fetch('/status?peek=1', { cache: 'no-store' })).json();
    st.textContent = `website: ${s.state} | room ${s.room ?? '-'} | junction ${s.lastJunction} | ` +
      `${s.locked ? 'locked' : 'unlocked'} | item ${s.item ? 'inside' : 'empty'} || ` +
      `internal: ${s.detail}${s.paused ? ' (paused)' : ''} | event ${s.event}/${s.routeLen} | sensors ${s.pattern} | debug ${s.debug ? 'on' : 'off'}`;
    const t = await (await fetch('/log?since=' + since, { cache: 'no-store' })).text();
    const nl = t.indexOf('\n');
    since = parseInt(t.substring(5, nl));
    const body = t.substring(nl + 1);
    if (body.length) {
      const atBottom = logEl.scrollTop + logEl.clientHeight >= logEl.scrollHeight - 20;
      logEl.textContent += body;
      if (logEl.textContent.length > 200000) logEl.textContent = logEl.textContent.slice(-100000);
      if (atBottom) logEl.scrollTop = logEl.scrollHeight;
    }
  } catch (e) { st.textContent = 'no connection to the robot'; }
  setTimeout(poll, 300);
}
poll();

// ---------- Joystick (manual drive). Space = stop (X). ----------
const spd = document.getElementById('spd');
spd.oninput = () => { document.getElementById('spv').textContent = spd.value; };
const mv = { f: 0, s: 0, t: 0 }, keys = {};
function stick(id, cb) {
  const el = document.getElementById(id), knob = el.firstElementChild;
  let pid = null;
  function set(e) {
    const r = el.getBoundingClientRect();
    let x = (e.clientX - r.left) / r.width * 2 - 1, y = (e.clientY - r.top) / r.height * 2 - 1;
    const m = Math.hypot(x, y);
    if (m > 1) { x /= m; y /= m; }
    knob.style.left = (50 + x * 50) + '%'; knob.style.top = (50 + y * 50) + '%';
    cb(x, -y);
  }
  el.addEventListener('pointerdown', e => { pid = e.pointerId; el.setPointerCapture(pid); set(e); });
  el.addEventListener('pointermove', e => { if (e.pointerId === pid) set(e); });
  const up = e => { if (e.pointerId !== pid) return; pid = null; knob.style.left = '50%'; knob.style.top = '50%'; cb(0, 0); };
  el.addEventListener('pointerup', up); el.addEventListener('pointercancel', up);
}
stick('mv', (x, y) => { mv.s = x; mv.f = y; });
stick('rt', (x, y) => { mv.t = x; });
window.addEventListener('keydown', e => {
  if (e.key === ' ') { c('X'); e.preventDefault(); return; }
  keys[e.key.toLowerCase()] = true;
});
window.addEventListener('keyup', e => { keys[e.key.toLowerCase()] = false; });
let busy = false, zeroSent = 3;
setInterval(() => {
  let f = mv.f, s = mv.s, t = mv.t;
  if (keys.w) f = 1; if (keys.s) f = -1; if (keys.a) s = -1; if (keys.d) s = 1; if (keys.q) t = -1; if (keys.e) t = 1;
  const sp = +spd.value;
  const F = Math.round(f * sp), S = Math.round(s * sp), T = Math.round(t * sp * 0.8);
  if (!F && !S && !T) { if (zeroSent >= 3) return; zeroSent++; } else zeroSent = 0;
  if (busy) return;
  busy = true;
  fetch(`/drive?f=${F}&s=${S}&t=${T}`).catch(() => {}).finally(() => { busy = false; });
}, 100);
</script>
</body>
</html>
)rawliteral";

static char logCopy[LOG_BUF_BYTES + 1];  // only the web task uses it

bool queueCommand(char c) {
  c = toupper(c);
  if (c == 0 || strchr("ABCFRLUWDXPQKOM", c) == NULL) return false;
  return xQueueSend(cmdQueue, &c, 0) == pdTRUE;
}

void replyCommand(char c) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  if (queueCommand(c)) {
    server.send(200, "text/plain", String("OK ") + (char)toupper(c));
  } else {
    server.send(400, "text/plain", "ERROR: unknown command or queue full (use A B C F R L U W D X P Q K O)");
  }
}

void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

// Robot state as the website names it (see Website/status_panel.php)
const char *webState() {
  if (paused || state == RS_FAULT) return "FAULT";
  switch (state) {
    case RS_IDLE:
    case RS_HOME:
    case RS_MANUAL:     return "IDLE";
    case RS_WAIT_ROOM:
    case RS_ARRIVED:    return "ARRIVED";
    default:            return returning ? "RETURNING" : "DELIVERING";
  }
}

bool robotIdle() {
  return !paused && (state == RS_IDLE || state == RS_HOME || state == RS_MANUAL);
}

void sendJson(const String &j) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

// Value of a string field in a flat JSON object, e.g. jsonField(body, "type") -> "dispatch"
String jsonField(const String &body, const char *key) {
  String k = String("\"") + key + "\"";
  int i = body.indexOf(k);
  if (i < 0) return "";
  i = body.indexOf(':', i + k.length());
  if (i < 0) return "";
  i++;
  while (i < (int)body.length() && body[i] == ' ') i++;
  if (i >= (int)body.length() || body[i] != '"') return "";
  int e = body.indexOf('"', i + 1);
  if (e < 0) return "";
  return body.substring(i + 1, e);
}

// Talal's website: POST /cmd {"type": "...", ...} -> {"ok":true} / {"ok":false,"error":"..."}
void handleWebsiteCmd() {
  String body = server.arg("plain");
  String type = jsonField(body, "type");
  const char *err = NULL;
  char c = 0;

  if (type == "dispatch") {
    String r = jsonField(body, "room");
    char rc = r.length() == 1 ? toupper(r[0]) : 0;
    if (!robotIdle()) err = "BUSY";
    else if (rc != 'A' && rc != 'B' && rc != 'C') err = "BAD_REQUEST";
    else c = rc;  // the PIN is not used yet: no keypad in this sketch
  } else if (type == "unlock") {
    if (!robotIdle()) err = "BUSY";
    else c = 'O';
  } else if (type == "stop") {
    c = 'P';
  } else if (type == "resume") {
    if (!paused && state != RS_FAULT) err = "NOT_STOPPED";
    else c = 'Q';
  } else if (type == "cancel") {
    if (returning && !robotIdle()) err = "BUSY";  // already on its way back
    else c = 'K';
  } else {
    err = "UNKNOWN_COMMAND";
  }

  if (err == NULL && !queueCommand(c)) err = "QUEUE_FULL";
  logPrintf("[website] POST /cmd %s -> %s\r\n", body.c_str(), err ? err : "ok");
  sendJson(err ? String("{\"ok\":false,\"error\":\"") + err + "\"}" : String("{\"ok\":true}"));
}

void handleCmd() {
  if (server.method() == HTTP_POST) {
    handleWebsiteCmd();
    return;
  }
  String a = server.arg("c");  // GET /cmd?c=A (test page)
  replyCommand(a.length() > 0 ? a[0] : 0);
}

void handleGo() {
  String a = server.arg("room");
  char r = a.length() > 0 ? toupper(a[0]) : 0;
  if (r == 'A' || r == 'B' || r == 'C') {
    replyCommand(r);
  } else {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(400, "text/plain", "ERROR: room must be A, B or C");
  }
}

void handleStop() {
  replyCommand('X');
}

// GET /status: the website's bridge polls this every second. events/alerts are handed over once,
// except with ?peek=1 (test page), which leaves them for the bridge.
void handleStatus() {
  bool peek = server.hasArg("peek");
  static char ev[WEB_EVENTS][80];
  static char ac[WEB_ALERTS][24];
  static char ad[WEB_ALERTS][80];
  int nEv, nAl;
  portENTER_CRITICAL(&webMux);
  nEv = webEventCount;
  nAl = webAlertCount;
  memcpy(ev, webEvents, sizeof(ev));
  memcpy(ac, alertCodes, sizeof(ac));
  memcpy(ad, alertDetails, sizeof(ad));
  if (!peek) {
    webEventCount = 0;
    webAlertCount = 0;
  }
  portEXIT_CRITICAL(&webMux);

  bool idle = robotIdle();
  bool showRoom = roomRun && state != RS_IDLE && state != RS_HOME;
  int lastJunction = (roomRun && !returning) ? min((int)eventIndex, 2) : 0;
  uint8_t p = readPattern();

  String j;
  j.reserve(1024 + nEv * 90 + nAl * 110);
  j += "{\"state\":\"";
  j += webState();
  j += "\",\"room\":";
  j += showRoom ? String("\"") + room + "\"" : String("null");
  j += ",\"lastJunction\":" + String(lastJunction);
  j += ",\"battery\":null";
  j += ",\"locked\":";      j += locked ? "true" : "false";
  j += ",\"item\":";        j += itemInside ? "true" : "false";
  j += ",\"obstacle\":false";
  j += ",\"alerts\":[";
  for (int i = 0; i < nAl; i++) {
    if (i) j += ",";
    j += String("{\"code\":\"") + ac[i] + "\",\"detail\":\"" + ad[i] + "\"}";
  }
  j += "],\"events\":[";
  for (int i = 0; i < nEv; i++) {
    if (i) j += ",";
    j += String("\"") + ev[i] + "\"";
  }
  j += "]";
  // Extra fields for testing (the website ignores them)
  j += String(",\"detail\":\"") + stateName(state) + "\"";
  j += ",\"paused\":";      j += paused ? "true" : "false";
  j += ",\"idle\":";        j += idle ? "true" : "false";
  j += ",\"event\":" + String(eventIndex) + ",\"routeLen\":" + String(routeLen);
  j += String(",\"pattern\":\"") + ((p >> 2) & 1) + ((p >> 1) & 1) + (p & 1) + "\"";
  j += ",\"debug\":";       j += debugOn ? "true" : "false";
  j += ",\"uptimeMs\":" + String(millis());
  j += "}";
  sendJson(j);
}

void handleLog() {
  bool incremental = server.hasArg("since");
  uint32_t since = incremental ? strtoul(server.arg("since").c_str(), NULL, 10) : 0;
  uint32_t head, from, lost = 0;
  size_t len;

  portENTER_CRITICAL(&logMux);
  head = logHead;
  uint32_t oldest = (head > LOG_BUF_BYTES) ? head - LOG_BUF_BYTES : 0;
  from = oldest;
  if (incremental) {
    if (since > head) since = oldest;          // robot was reset: send what we have
    if (since < oldest) lost = oldest - since; // client too slow: part was overwritten
    else from = since;
  }
  len = head - from;
  for (size_t i = 0; i < len; i++) {
    logCopy[i] = logBuf[(from + i) % LOG_BUF_BYTES];
  }
  portEXIT_CRITICAL(&logMux);
  logCopy[len] = 0;

  String out;
  out.reserve(len + 64);
  if (incremental) {
    out += "next=" + String(head) + "\n";
    if (lost > 0) out += "[log: " + String(lost) + " bytes overwritten]\n";
  }
  out += logCopy;
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain", out);
}

// GET /drive?f=..&s=..&t=..: joystick (forward, slide right, rotate clockwise; each -MANUAL_MAX_PWM..+MANUAL_MAX_PWM).
// The page sends it every 100 ms while a stick is held. A non-zero value switches the robot to manual drive.
void handleDrive() {
  int f = constrain((int)server.arg("f").toInt(), -MANUAL_MAX_PWM, MANUAL_MAX_PWM);
  int s = constrain((int)server.arg("s").toInt(), -MANUAL_MAX_PWM, MANUAL_MAX_PWM);
  int t = constrain((int)server.arg("t").toInt(), -MANUAL_MAX_PWM, MANUAL_MAX_PWM);
  portENTER_CRITICAL(&manualMux);
  manualF = f; manualS = s; manualT = t; manualAt = millis();
  portEXIT_CRITICAL(&manualMux);
  if ((f || s || t) && state != RS_MANUAL) queueCommand('M');
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "text/plain", "OK");
}

// GET /reset: stop the motors, then restart the ESP32 (same as pressing EN). Wi-Fi drops for ~3 s.
void handleReset() {
  char x = 'X';
  xQueueSend(cmdQueue, &x, 0);   // Motion task stops the motors on its next cycle (10 ms)
  logPrint("[web] RESET requested: restarting...\r\n");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "text/plain", "Restarting. Reconnect to Mecanum_Robot in a few seconds.");
  vTaskDelay(pdMS_TO_TICKS(300)); // let the reply go out and the motors stop
  ESP.restart();
}

void webTask(void *param) {
  (void) param;
  while (1) {
    server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

void webBegin() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  server.on("/", handleRoot);
  server.on("/cmd", handleCmd);
  server.on("/go", handleGo);
  server.on("/stop", handleStop);
  server.on("/status", handleStatus);
  server.on("/log", handleLog);
  server.on("/reset", handleReset);
  server.on("/drive", handleDrive);
  server.begin();
  xTaskCreatePinnedToCore(webTask, "Web", 8192, NULL, 1, NULL, 0);
  logPrintf("Wi-Fi AP \"%s\" (password %s): open http://%s\r\n",
            AP_SSID, AP_PASSWORD, WiFi.softAPIP().toString().c_str());
}

// #####################################################################
// Setup / loop
// #####################################################################
void setup() {
  initMotorPins();  // every motor pin OUTPUT + LOW first (GPIO 12 must not float high after boot)
  drive(0, 0);
  Serial.begin(115200);
  cmdQueue = xQueueCreate(16, sizeof(char));
  lineSensorBegin();

  logPrint("Step 4 turn test (ESP32 DevKit V1)\r\n");
  logPrintf("Step 1 (frozen): BASE_SPEED=%d STRAFE=%d STRAIGHT_BIAS=%d BRAKE_MS=%lu EVENT_CONFIRM=%d LOST_MS=%lu\r\n",
                (int)BASE_SPEED, (int)STRAFE, (int)STRAIGHT_BIAS, (unsigned long)BRAKE_MS,
                EVENT_CONFIRM, (unsigned long)LOST_MS);
  logPrintf("Turn: ADVANCE_MS=%lu TURN_SPEED=%d TURN_MIN_MS=%lu TURN_BRAKE_MS=%lu CROSS_MIN/MAX_MS=%lu/%lu EVENT_STOP_MS=%lu\r\n",
                (unsigned long)ADVANCE_MS, (int)TURN_SPEED, (unsigned long)TURN_MIN_MS,
                (unsigned long)TURN_BRAKE_MS, (unsigned long)CROSS_MIN_MS, (unsigned long)CROSS_MAX_MS,
                (unsigned long)EVENT_STOP_MS);
  logPrintf("Return: RETURN_TO_STATION=%d ARRIVE_WAIT_MS=%lu UTURN_MIN_MS=%lu\r\n",
                RETURN_TO_STATION, (unsigned long)ARRIVE_WAIT_MS, (unsigned long)UTURN_MIN_MS);
  logPrintf("Acquire: ACQ_SPEED=%d ACQ_YAW=%d ACQ_SEARCH_YAW=%d ACQ_MIN_MS=%lu ACQ_STABLE_READS=%d\r\n",
            (int)ACQ_SPEED, (int)ACQ_YAW, (int)ACQ_SEARCH_YAW, (unsigned long)ACQ_MIN_MS, ACQ_STABLE_READS);
  logPrintf("MIN_PWM=%d RL_REVERSE_GAIN=%.2f SLOW_PAIR_GAIN=%.2f YAW_CORR=%d\r\n", MIN_PWM, RL_REVERSE_GAIN, SLOW_PAIR_GAIN, (int)YAW_CORR);
  webBegin();
  logPrint("Commands (Serial or web): A/B/C = run to room, F = follow line only, R/L = turn here, U = U-turn here, W = wheel test, D = debug log on/off, P/Q = pause/resume, K = cancel, O = unlock, X = stop\r\n");

  xTaskCreatePinnedToCore(motionTask, "Motion", MOTION_STACK, NULL,
                          MOTION_PRIORITY, &motionTaskHandle, MOTION_CORE);
}

void loop() {
  vTaskDelete(NULL);
}