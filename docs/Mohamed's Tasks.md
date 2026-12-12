# Mohammed: Firmware, Integration & Lead Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** Everything the robot decides and does on its own (FreeRTOS, line following, state machine), merging the team's work, and running the project.

_Updated Dec 12, 2026._

---

## Read this together with the Requirement Documentation

Give your AI **both files**: this brief and the `Requirement Documentation`.

- The requirements document says **what** the full design does, and its "Scope status" table and _Prototype_ notes say what the prototype actually does. This brief says **which part is yours and how**.
- Where the two differ, **this brief wins**: it contains newer decisions.
- Everything under "Optional Features" in the requirements document is **out of scope**.

**Decisions (as built, Dec 12)**

- Robot board: **Jaafer's ESP32 DevKit V1** (classic ESP32, ESP-WROOM-32, 30-pin). **Not** an ESP32-S3.
- Lock: **SG90 servo latch on GPIO 32** (moved from 23 on Dec 12).
- Compartment: **Talal's PCB**: 4×4 keypad through a PCF8574 (0x20), 16×2 I²C LCD (0x27 or 0x3F, found at boot) through the BSS138 level shifter, latch servo, **buzzer on GPIO 25** (HIGH = on, not on the expander). It sits inside the compartment with the batteries.
- **No door sensor and no item sensor.** The item flag is set at dispatch and cleared on collection. The receiver presses **#** after taking the item, or the compartment locks itself after 2 min.
- **Obstacles: stop and wait only.** The HC-SR04 is **fixed facing forward** (ultrasonic servo dropped Dec 10), powered from **3.3 V**, TRIG 33 / ECHO 35 wired directly (no divider). Stop below 20 cm, drive on at 25 cm or more. After 30 s: PATH_BLOCKED alert, keep waiting.
- **No return trip** (dropped Dec 11). The robot stays at the room; staff carry it back and press **"At station"** (H).
- **No fuse, no main switch, no e-stop switch** (dropped Dec 10). **Make sure none of these appear in the report as fitted.**
- **No gyro** (dropped Dec 11). Turns: advance until the robot's centre is over the junction, rotate, then re-acquire the line.
- **No heartbeat** (FR-38 not implemented). The robot carries on if the laptop link drops.
- IR line sensors: **3 KY-033 modules** on GPIO 34, 39, 36, 20.1 mm apart, 17 mm above the floor, from 3.3 V.
- **Demo track: Talal's printed banner** (wider than 120 cm, 2 m long, lines 14–15 mm). Route: station, J1 (Room A, right), J2 (Room B, left), right-hand corner to Room C.
- Motors: ENA/ENB jumpers ON, PWM on the IN pins, motors straight from the battery through the L298Ns. Per-motor gains in `Motors.cpp`: `RL_REVERSE_GAIN` 1.5, `SLOW_PAIR_GAIN` 1.35 (FL + RR are the slower pair).
- Power: 2S 18650 (2× ALZAK 1300 mAh), **no protection board, no measurement** (`"battery": null`). MP1584EN 5 V buck for the electronics.
- **Firmware style: procedural modules** in `Firmware/lib/`. Talal's `Compartment` and `Buzzer` stay classes. The web link is the procedural `Comm` module (same API as Talal's website).

---

## Deadlines

|Date|What|
|---|---|
|**Sun Dec 13**|Report and demo (moved from Dec 10)|

The instructor's condition: **the results in the presentation must not differ from those in the report.** Freeze the firmware after today's final tests and report only those numbers. Anything that didn't make it goes under limitations or future work.

---

## Your tasks

|Task|Done when|Status|
|---|---|---|
|Firmware steps 1–6 (see "Implementation plan")|Full delivery works on the robot|**Done** (step 6 committed Dec 12: "keypad needs PINs")|
|Set real receiver PINs on the website and test a full delivery with the keypad for Rooms A, B and C|Correct PIN unlocks, # finishes, wrong PIN ×3 and no-PIN 2 min each reach FAILED|To do (Dec 12)|
|Tune the latch servo pulse widths (`COMP_SERVO_LOCKED_US` / `UNLOCKED_US`, now 1000 / 2000 µs) on the real latch|Latch holds when locked and frees the door when unlocked|Check|
|Final tests; record the results (see "Results to record")|Numbers ready for the report|Dec 12|
|One final Wokwi simulation of the firmware, with screenshots|Simulation file and screenshots in the repo|Dec 12|
|Walk Jaafer and Talal through the full code (tasks, queues, semaphore, mutexes, state machine)|Both can answer the instructor's questions on tasks and variables|Dec 12 night (1+ hour)|
|Your report sections: objectives, design (FreeRTOS tasks, API table, state machine, algorithm), firmware implementation, simulation|Written in Overleaf|Talal coordinates|
|Review the full report before submission|No fuse, main switch, e-stop, ultrasonic servo, return trip, door/item sensor or heartbeat described as working|Dec 13|
|Redraw the diagrams that no longer match (block + task, class, state, sequence)|Diagrams match the prototype|See "Diagrams"|

**Results to record:** junction detection and turns per room (target 19/20, NFR-09), deliveries per room (target 9/10), stopping distance from the room mark (NFR-10, within 5 cm), obstacle stop distance and reaction, speed in m/s (NFR-03), 500 g payload (NFR-12). Measure only what you will put in the report.

---

## Requirements you own

|Requirement|Your part (prototype)|
|---|---|
|FR-14–16, FR-18, NFR-03, NFR-10|Line following, count-based route table, junction turns, arrival, line-lost / turn-failed fault + Resume|
|FR-19, FR-21, FR-22, NFR-04|Obstacle stop, wait, 30 s PATH_BLOCKED alert (no return)|
|FR-09, FR-11, FR-23–27, FR-29, FR-30, NFR-05|Delivery state machine and its tick-count deadlines: 60 s re-lock, 2 min PIN, 2 min collection; arrival buzzer; failures keep the item locked|
|FR-12, FR-13, FR-32, FR-33|Robot side of cancel, stop/resume and unlock override|
|NFR-01, NFR-08, NFR-16|FreeRTOS tasks and procedural modules; latch locked before every move, unlock refused while moving|
|NFR-09|Reliability tests (with Jaafer)|

Cut, future work: FR-08, FR-10, FR-17, FR-20, FR-28, FR-37, FR-38.

---

## Implementation plan (complete)

|Step|Subsystem|Status|
|---|---|---|
|1|**Motion alone**: line following with mecanum strafe correction, event detection|Done, frozen Dec 5|
|2|**Safety alone**: periodic ultrasonic task + stop semaphore|Done Dec 11 (on the robot)|
|3|**Motion + Safety**: stop task, obstacle flag, stop hold|Done Dec 11|
|4|**Motion ↔ Delivery**: event and command queues, count-based route table, junction turns (advance + rotate + re-acquire)|Done Dec 11–12|
|5|**Delivery state machine + website control** on FreeRTOS (`Comm` module serving Talal's API)|Done Dec 12 (~1 am)|
|6|**Integration**: Talal's `Compartment` and `Buzzer` merged; keypad PIN, # to collect, failures|Done Dec 12; full PIN test still to run|

The earlier Arduino test sketches stay in `Firmware/Arduino Sketches/` (Step1_Motion, Step1_Strafe_Test, Step4_Turn_Test, Final). `src/main.cpp` is the firmware.

---

## Firmware structure (as built)

|Task|Core|Priority|Type|Job|
|---|---|---|---|---|
|Safety|1|4|Periodic, 50 ms (`vTaskDelayUntil`)|HC-SR04 → obstacle flag; gives `stopSemaphore` once when an obstacle appears|
|Stop|1|4|Aperiodic: sleeps on `stopSemaphore`|Stops the motors at once if Motion is driving forward (deferred handling, no waiting for Motion's next cycle)|
|Motion|1|3|Periodic, 10 ms (`vTaskDelayUntil`)|Line following, events, junction actions, stop hold, joystick drive|
|Delivery|1|2|Aperiodic: waits on the event queue, wakes at least every 20 ms|Route table, state machine, keypad/LCD/buzzer, deadlines|
|Comm|0|1|Aperiodic: web requests|Wi-Fi access point, website API, test page, log|

- **Queues:** `motionEventQueue` (Motion → Delivery: junction, mark, line lost, turn failed, path blocked), `motionCmdQueue` (Delivery → Motion: STOP, FOLLOW, STRAIGHT, TURN_RIGHT, TURN_LEFT, UTURN, PAUSE, RESUME, MANUAL, WHEEL_TEST), `deliveryCmdQueue` (Comm / Serial → Delivery: command letters + PIN).
- **Binary semaphore:** `stopSemaphore` (Safety → Stop task).
- **Mutexes:** I²C bus (LCD + keypad), Delivery's status snapshot, joystick values, log buffer, website event/alert lists.
- **Shared flag:** `obstacle` is a `volatile bool` written only by Safety (single read/write, no mutex needed).
- **Stop reasons:** obstacle (only in states that drive forward; ignored while rotating on the spot) and website stop (every state). Motion holds the stop and shifts the current state's timers by the paused time, so a turn continues where it stopped.
- **Timeouts:** tick-count deadlines owned by the task that checks them (no software timers, no task notifications).
- **States:** IDLE → DELIVERING → AT_ROOM (WAIT_PIN → COLLECT → DONE, or FAILED) → "At station" → IDLE; also TEST and MANUAL. Website states: IDLE, DELIVERING, ARRIVED, FAULT (stop or fault).
- **Route tables (event count):** A = right, stop. B = straight, left, stop. C = straight, straight, right, stop.
- **Wi-Fi:** SSID `Mecanum_Robot`, password `12345678`, `http://192.168.4.1`. `POST /cmd`, `GET /status` (website); test page, `/log`, `/drive` (joystick), `/reset`.
- **Command letters** (test page / Serial): A B C run, F follow test, R L U turn tests, W wheel test, D debug, X stop, M joystick, P / Q stop / resume, K cancel, O unlock, H at station.
- **PWM:** 8 motor pins on LEDC channels 0–7 (`analogWrite`), latch servo on channel 15 (`-DCOMP_SERVO_CHANNEL=15`).
- **Boot:** all motor pins OUTPUT + LOW first (GPIO 12 must stay low at boot, GPIO 2 low while uploading). The latch servo is attached before Wi-Fi starts.
- **Toolchain:** PlatformIO board `esp32doit-devkit-v1`, Arduino-ESP32 core 3.x, `build_src_filter = +<main.cpp>`.

**Pins (ESP32 DevKit V1):** motors FR 27/26, FL 12/13, RR 4/2, RL 17/16 (first pin = forward); IR 34, 39, 36; HC-SR04 TRIG 33 / ECHO 35; I²C 21/22; latch servo 32; buzzer 25. Free: 5, 14, 15, 18, 19, 23.

### Tuning (Motion.cpp)

|Value|Setting|
|---|---|
|`BASE_SPEED` / `STRAFE` / `YAW_CORR` / `STRAIGHT_BIAS`|100 / 50 / 15 / 4|
|`BRAKE_MS` / `EVENT_CONFIRM` / `LOST_MS` / `SWEEP_FIRST_MS`|60 / 2 / 800 / 150|
|`JUNCTION_IGNORE_MS` / `START_IGNORE_MS` / `EVENT_STOP_MS`|600 / 1000 / 500|
|`ADVANCE_MS` (sensor 14.6 cm ahead of the turning centre, 33 cm/s)|~518|
|`TURN_SPEED` / `TURN_SLOW_SPEED` / `TURN_MIN_MS` / `TURN_TIMEOUT_MS`|110 / 75 / 550 / 3000|
|Re-acquire: `ACQ_SPEED` / `ACQ_MIN_MS` / `ACQ_STABLE_READS` / `ACQ_MAX_MS`|70 / 600 / 20 / 2500|
|`BLOCKED_MS`|30000|

**Results already logged for the report (step 1):** junction detection rose from about 74% (narrow tape) → 93% (straight bias + 2-read confirmation) → **24/24** (counter-slide brake), in both directions.

---

## Diagrams

Still to redraw so they match the prototype: the block and task diagram (5 tasks above, no e-stop, no servo mount, buzzer on GPIO), the class diagram (now `Compartment` and `Buzzer` classes plus a module diagram), the state diagram (no RETURNING, AT_ROOM phases, FAULT + Resume, "At station"), and the sequence diagram (no return trip, # to collect).

---

## Battery handling (no protection board, no measurement)

- **Before and after every session,** measure each cell with the multimeter. Recharge when the pack is about **7.0 V** or any cell is below **3.5 V**. Never run a cell below **3.0 V**.
- Charge in the **XTAR MC2 Plus**. **Never charge the two cells in series as a pack.**
- Cell 1 was over-discharged on Dec 5 (2.2 V): if it drops more than ~0.1 V within 24 h of a full charge, replace it.
- With no main switch, take the cells out when the robot is parked.

---

## Risks to manage

- **You're the only one who knows the firmware.** The code walkthrough tonight is what lets Jaafer and Talal answer the instructor's questions.
- **The report must match the robot.** Many features were cut late; check every section against the Scope status table.
- **The full keypad flow has not been tested end to end with real PINs yet.** Test it before freezing.
- **Battery:** no protection, no measurement, no switch. Follow "Battery handling".

---

## Instructions for your AI assistant

> You are helping Mohammed, the team lead and firmware developer of a student delivery robot: ESP32 DevKit V1 (classic ESP32, ESP-WROOM-32, 30-pin) running FreeRTOS, 4 TT motors with mecanum wheels on 2 L298N drivers (ENA/ENB jumpers on, PWM on the IN pins), 3 KY-033 IR line sensors (GPIO 34, 39, 36) 20.1 mm apart on a 14–15 mm line printed on a banner, an HC-SR04 fixed facing forward (TRIG 33, ECHO 35, 3.3 V, stop and wait only), and Talal's compartment PCB (PCF8574 keypad at 0x20 and 16×2 LCD on I²C 21/22, SG90 latch servo on GPIO 32, buzzer on GPIO 25). The firmware is complete (steps 1–6, Dec 12) and procedural: modules Motors, LineSensor, Events, RobotLog, Safety, Motion, Delivery, Comm in Firmware/lib/; only Talal's Compartment and Buzzer are classes. Tasks: Safety (core 1, priority 4, periodic 50 ms), Stop (core 1, priority 4, waits on a binary semaphore), Motion (core 1, priority 3, periodic 10 ms), Delivery (core 1, priority 2, waits on a queue, wakes every 20 ms), Comm (core 0, priority 1, web requests); queues, mutexes and one binary semaphore, no task notifications or software timers. Cut and not to be described as working: return to station (robot is carried back, then "At station"), door and item sensors, fuse, main switch, emergency stop switch, ultrasonic servo, gyro, heartbeat (FR-38), battery measurement, obstacle sidestep. The report and demo are due Sunday Dec 13, and the presentation results must match the report. Do not change tuned values in Motion.cpp or Motors.cpp unless Mohammed asks. Flag anything that would change pins, the website API or the schedule. Treat the attached Requirement Documentation as the scope, using its Scope status table and Prototype notes for what was built; its Optional Features are out of scope. Where it conflicts with this brief, follow this brief. When Mohammed is stuck, find where he is in the task table, give him the next single step, and tell him how to check it worked.
