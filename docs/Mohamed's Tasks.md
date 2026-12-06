# Mohammed: Firmware, Integration & Lead Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** Everything the robot decides and does on its own (FreeRTOS, line following, state machine), merging the team's work, and running the project.

_Updated Dec 6, 2026._

---

## Read this together with the Requirement Documentation

Give your AI **both files**: this brief and the `Requirement Documentation`.

- The requirements document says **what** the system must do. This brief says **which part is yours and how**.
- Where the two differ, **this brief wins**: it contains newer decisions.
- Everything under "Optional Features" in the requirements document is **out of scope** unless Mohammed approves it.

**Decisions made after the requirements document**

- Robot board: **Jaafer's ESP32 DevKit V1** (classic ESP32, ESP-WROOM-32, 30-pin). **Not** an ESP32-S3.
- Lock: **SG90 servo latch** (no solenoid, no 12 V boost converter)
- LCD: **16×2** with I²C backpack
- Item sensor: **IR proximity module** (FC-51, proposed, to be confirmed)
- **Obstacles: stop and wait only.** The sidestep was **cut on Dec 6** (future work). The HC-SR04 stays on its SG90 servo mount (GPIO 32), facing forward while driving. The VL53L0X sensors are dropped.
- IR line sensors: **3 KY-033 TCRT5000 modules** (left, centre, right on GPIO 34, 39, 36), **20.1 mm apart centre-to-centre, 17 mm above the floor**. The line tape is cut to **about 14 mm**, narrower than the sensor spacing. **3 sensors are kept** (24 of 24 junctions in the final step-1 batch); the extras are spares.
- **Drift correction: mecanum strafe.** The robot slides sideways while driving forward instead of turning (decided Dec 3).
- **Demo route:** station, J1 (Room A, right), J2 (Room B, left), then a right-hand corner to Room C. No "+" junctions. The final demo covers Rooms A, B and C.
- Motors: **ENA/ENB jumpers ON**, speed by PWM on the IN pins; motors powered straight from the battery through the L298Ns
- Power: **MP1584EN 5 V buck** for the ESP32, servos and sensors; **F5AL250V fuse** (owned) in an inline 5×20 mm holder; **KCD1 rocker switch, 6 A** as the e-stop (motor power only)
- Battery: 2× ALZAK 18650 1300 mAh 5C (2S). **No protection board** (decided Dec 6). **No battery measurement** (cut Dec 6, so the left IR stays on GPIO 34): cells are checked with a multimeter (see "Battery handling").
- Keypad, door sensor, item sensor and buzzer go through **PCF8574 I²C expanders** (the ESP32 has almost no free pins)
- **Firmware style: procedural modules** (structs + functions, one module per subsystem in `Firmware/lib/`). Talal's `CommLink` and `Compartment` stay classes. NFR-16 is updated to match.
- Out of scope: sleep mode (conflicts with the always-on access point), sidestep, battery measurement; all listed as future work
- Still open: what happens if the door closes with no item (UC-04), and the minimum item size (NFR-13)

---

## Deadlines

|Date|What|
|---|---|
|**Dec 10**|Presentation|
|**Dec 10 (midnight)**|Report due (moved earlier from Dec 13)|

The instructor's condition: **the results in the presentation must not differ from those in the report.** So freeze the scope before the final tests and report only those numbers. Anything that didn't make it goes under limitations or future work.

**Proposed plan (adjust as needed):**

|Date|Goal|
|---|---|
|Dec 6–7|Steps 2 and 3: obstacle stop on the robot|
|Dec 7–8|Step 4: junction turns and the route table (Rooms A, B, C and the return trips)|
|Dec 8|Step 5 essentials and merging Talal's classes. **Feature freeze at the end of Dec 8**|
|Dec 9|Final tests; record the results (junction test, deliveries per room, stopping accuracy, obstacle stop)|
|Dec 10|Report finished; presentation|

---

## Your tasks

|Task|Done when|Status|
|---|---|---|
|Run the kick-off meeting. Hand Jaafer the parts and Talal your NodeMCU-32S.|Chassis, message format and class shape agreed|Done|
|Draw the track and send it to Jaafer.|Track drawing sent|Done|
|Receive the robot from Jaafer (after his IR line test).|Robot in hand|Done (Dec 2–3)|
|Firmware, built one subsystem at a time (see "Implementation plan"): Motion, Safety, Motion + Safety, Motion ↔ Delivery, Delivery state machine.|Steps 1–5 work on the robot|Step 1 done and frozen (Dec 5). Step 2 next|
|Line following + tuning on the floor, room and station marks, obstacle stop. Junction test (3 vs 5 IR) and low-speed test.|Robot follows the demo track, stops at every junction and mark, and passes 19 of 20 per junction|Line following and junction detection done (24/24 in the last batch). Junction **turning** not implemented yet. Formal 20-pass junction test and low-speed test on Dec 9|
|Joint session with Jaafer: mount the compartment.|Compartment on the robot|Jaafer is building the second layer, the ultrasonic stand, the battery mount and the compartment|
|Merge Talal's `CommLink` and `Compartment`. Delivery state machine (dispatch → drive → arrive → PIN → return). Essential failures: obstacle, wrong PIN, link lost → return to station. Joint tests with Jaafer.|Full delivery works end to end|Talal's keypad/LCD code is tested on his ESP32-S3; only pin changes are needed for the robot|
|Wokwi simulation of each step, with screenshots.|Simulation files and screenshots in the repo|Deferred: hardware first. The step 1 diagram needs updating to the final strafing code|
|Objectives + questions, research plan, design (FreeRTOS, API table, state machine, algorithm), firmware implementation, simulation; your report sections.|Sent to Talal / written in Overleaf|Talal coordinates the report and owns the Overleaf project|

---

## Requirements you own

|Requirement|Your part|
|---|---|
|FR-14–18, NFR-03, NFR-10|Line following, junctions, route table, arrival, return, line loss (UC-06, UC-09)|
|FR-19, FR-21, FR-22, NFR-04|Obstacle stop, wait, blocked route (UC-07). FR-20 (sidestep) is cut|
|FR-08, FR-09, FR-11, FR-26–29, NFR-05|All timers and the delivery state machine: loading, re-lock, interlock, collection, no response, door left open|
|FR-23, FR-25|Buzzer on arrival; acting on wrong-PIN lockout (return to station)|
|FR-37, FR-38|Firmware side: e-stop fault state; return to station on link loss|
|NFR-01, NFR-08, NFR-16|FreeRTOS tasks and procedural modules; never move with the compartment open|
|NFR-09|Reliability tests (with Jaafer)|

**Open decisions to settle:** door closed with no item (UC-04), minimum item size (NFR-13).

**Documents:** the Requirement Documentation is updated (Dec 6: sidestep and battery measurement cut, NFR-16 procedural, tape width, hardware list, pin budget). Still to redraw: the block-and-task diagram, the class diagram (now only `CommLink` and `Compartment`, or a module diagram), and any sidestep states in the state and sequence diagrams.

---

## What you owe the others

|What|To|
|---|---|
|Track drawing (dimensions, junction spacing, tape width, mark width ≥ 8 cm)|Jaafer (done)|
|Updated plan and dates whenever something changes|Both|
|Your report sections and test results|Talal (report coordinator)|

---

## Track and line following (final, step 1 frozen Dec 5)

- Line tape cut to **about 14 mm** (from 20.3 mm rolls); sensors **20.1 mm** apart centre-to-centre, **17 mm** above the floor. Junction branches and marks are full-width tape; marks **≥ 8 cm wide**, so all three sensors cross them.
- Because the sensor spacing is wider than the line, **drift reads 100, 001 or 000 (line between two sensors), never 011/110**. On the narrow tape, 011/110/111 only appear on junction or mark tape.
- **Correction:** mecanum strafe. Forward at `BASE_SPEED` plus a sideways slide of ±`STRAFE`, a constant `STRAIGHT_BIAS` against the robot's drift, and a short counter-slide (`BRAKE_MS`) when the centre sensor reaches the line, so the robot stops on the line instead of swinging past it.

|L C R|Meaning|Action|
|---|---|---|
|010|Centred|Straight (counter-slide for 60 ms if it just arrived from a correction)|
|100 / 001|Line under the left / right sensor|Slide left / right|
|000|Line between two sensors, or past an outer one|Keep the last correction; if there was none, search toward the overshoot side; if the side is unknown (start, after a pause), sweep. **Line lost** after 800 ms|
|011 / 110|Junction or corner|Event after **2 consecutive reads**|
|111|Room or station mark, a junction block crossed off-centre, or a T met from its stem on the way back|Event after 2 reads|
|101|Only seen on junction tape|Drive straight|

**Frozen tuning (Motion.cpp):**

|Value|Setting|
|---|---|
|`BASE_SPEED`|100|
|`STRAFE` / `STRAIGHT_BIAS`|50 / 4|
|`BRAKE_MS`|60|
|`EVENT_CONFIRM`|2|
|`LOST_MS` / `SWEEP_FIRST_MS`|800 / 150|
|`JUNCTION_IGNORE_MS`|600 (after resuming, branch patterns are ignored while still on the junction tape)|
|`JUNCTION_PAUSE_MS`|3000 (step 1 test only: pause, then straight; Delivery replaces this in step 4)|

**Results for the report:** junction detection rose from about 74% (narrow tape) → 93% (straight bias + 2-read confirmation) → **24/24** (counter-slide brake), in both directions. With the brake, the centre sensor is on the line 60% of the time instead of 22%. The logs are saved for the report.

**What this means for step 4:**

- **Count events; don't trust the side.** With 3 sensors a junction crossed off-centre can read the wrong side (a right branch once read 110) or 111. The route table lists event 1, 2, 3… and the action for each.
- **Crossing a junction "straight" must really go straight.** Once, the robot resumed off-centre and followed the branch tape. During the ignore window, drive straight without corrections.
- **Ignore the station mark at departure** until the robot has left it.
- **Return trips:** coming back from Room A or B, the robot meets the main corridor head-on as a T and reads **111**, the same as a room or station mark. The return route table must list that T explicitly (e.g. B → station: T 111 = turn right, J1 = straight, 111 = station stop).

---

## Implementation plan

Each subsystem is built and tested **in isolation**, as its own file in `src/`, and only combined once it works. Shared code lives in `Firmware/lib/` (Motors, LineSensor, Events, Motion).

|Step|Subsystem|What's in the file|Check|Status|
|---|---|---|---|---|
|1|**Motion alone**|One task on core 1 with `vTaskDelayUntil` every 10 ms: read IR, strafe-correct, detect events, print them; test mode pauses 3 s at each event|Each event prints **once**; the robot stops at every junction and mark|**Done, frozen Dec 5**|
|2|**Safety alone**|Periodic Safety task (50 ms) reads the ultrasonic + e-stop; when too close, a binary semaphore wakes an aperiodic task that stops / prints `STOP`|Distance < 20 cm or e-stop off → `STOP` within one cycle|Next (`src/Step2_Safety.cpp` scaffold exists)|
|3|**Motion + Safety**|Steps 1 and 2 joined: stop semaphore + stop flags|Robot stops for an obstacle and resumes when it clears||
|4|**Motion ↔ Delivery**|Event and command queues; Delivery holds the route table (event count) and sends turn / straight / stop; junction turns|The event sequence for Rooms A, B and C (and the returns) produces the right turns||
|5|**Delivery state machine**|States and tick-count timeouts; compartment and comm stubbed with switches|Normal, no response, wrong PIN and link lost each reach the right state||
|6|**Integration**|Talal's `CommLink` and `Compartment` replace the stubs|End-to-end delivery||

**Who writes what:**

- **AI (Claude Code):** only the current step's scaffolding: pins, task creation, and the queue or semaphore that step introduces. It builds the code to confirm it compiles and commits after each step.
- **Mohammed:** the current step's logic, marked TODO (Motion's loop, route table, Delivery's state machine, timeout checks).
- **AI reviews** Mohammed's logic before moving to the next step. It never jumps ahead or fills in the TODOs.

**Tools:** firmware work in Claude Code on the repo (this brief is in the repo as `docs/Mohamed's Tasks.md`; it is not loaded automatically, so start each Claude Code session by telling it to read this file and the Requirement Documentation); concepts, design decisions that affect teammates, and the report in the project chat. Build with PlatformIO (`build_src_filter` picks the step's file in `src/`).

---

## Firmware structure

|Task|Priority|Core|Type|Job|
|---|---|---|---|---|
|Safety|Highest|1|Periodic, 50 ms (20 Hz)|Obstacle, e-stop → signal Motion to stop|
|Motion|High|1|Periodic, 10 ms (`vTaskDelayUntil`)|Line following, event detection, motors|
|Delivery|Medium|1|Aperiodic: sleeps on the event queue|State machine, route table, Compartment|
|Comm|Low|0|Aperiodic: wakes on laptop messages|`CommLink` (Talal's class)|

- **Delivery's queue timeout (~100 ms)** only lets it check its deadlines; its work is event-driven.
- **E-stop:** if read by an ISR, the interrupt is aperiodic and wakes Safety through a binary semaphore (deferred interrupt handling); if polled, it is part of Safety's 50 ms cycle.
- **Heartbeat (FR-38):** Comm records when the last heartbeat arrived; Delivery checks whether it is more than 5 s old.
- Motion → Delivery: event queue (junction, mark, line lost).
- Delivery → Motion: command queue.
- Shared robot status behind a mutex.
- **Stop signal:** a binary semaphore wakes Motion fast; stop reasons (obstacle, e-stop, admin stop, door open) are flags that Motion checks before every motor write, so the robot stays stopped while any reason holds. (Task notifications and software timers are not used: the instructor treats them as non-core.)
- **Timeouts** (loading, re-lock, receiver, collection, blocked path, heartbeat): tick-count deadlines checked by the task that owns them; Delivery waits on its queue with a short timeout (~100 ms) so it wakes to check them.
- **I²C:** call `Wire.begin(21, 22)` once; pass `Wire` and one `i2cMutex` to every class that uses the bus (Talal's `Compartment`, the door/item/buzzer expander).
- **PWM:** the classic ESP32 has 16 LEDC channels. ENA/ENB jumpers are ON, so each motor uses 2 PWM pins (forward: IN1 = PWM, IN2 = LOW; reverse: swapped) → 8; servos 2 (latch, ultrasonic) → 10 total. Motors ~1–20 kHz and servos at 50 Hz on separate LEDC timers.
- **IR:** poll the IR pins in the Motion task; no interrupts on GPIO 36/39 (they can glitch while Wi-Fi is active). Keep IR on direct GPIO, never on the I²C expander.
- **Ultrasonic:** on its servo (GPIO 32), pointed forward while driving (15–20 readings per second for NFR-04). After a 180° turn for the return trip it still faces the direction of travel (NFR-08). The side sweep belonged to the sidestep, which is cut.
- **Servos:** attach them only after Wi-Fi is up, and never move both at once (shared 5 V buck, about 2 A continuous).
- **No separate UI task:** the keypad, LCD and buzzer belong to Talal's `Compartment` class, which Delivery calls on each wake (~100 ms, inside NFR-06's 500 ms).
- **Admin unlock override (FR-33):** accepted only while the robot is stopped; if the command arrives while moving, stop first, then unlock (NFR-08).
- **Battery:** not measured (cut Dec 6). The status message sends `"battery": null`. See "Battery handling".
- **E-stop sense:** GPIO 15, high = released.
- **Boot:** GPIO 12 must stay low at boot and GPIO 2 low while uploading (both are motor pins); reset and upload test with drivers powered and wheels off the ground. If flashing fails once the drivers are wired, check these two first.
- **Buzzer on the PCF8574:** the expander sinks ~25 mA but sources only ~0.1 mA, so wire the buzzer + to 5 V and − to the pin (LOW = on), or use an NPN transistor. Tell Jaafer before it is soldered.
- **Hardware checks on the robot:** KY-033 modules powered from 3.3 V (at 5 V their outputs exceed the ESP32 input limit); HC-SR04 ECHO through a 5 V → 3.3 V divider before GPIO 35.
- **Toolchain:** PlatformIO board `esp32doit-devkit-v1`, Arduino-ESP32 core 3.x (3.3.12): `analogWrite` / `ledcAttach` API, not the 2.x `ledcSetup`.
- **Libraries:** same `lib_deps` list and versions as Talal's bench project; they must support the classic ESP32 (his bench board is now an ESP32-S3).
- **Wokwi:** part type `wokwi-esp32-devkit-v1`; serial wired to `esp:TX0` / `esp:RX0`; end prints with `\r\n`. **Simulation files and screenshots are required deliverables**; deferred until the hardware works.

---

## Battery handling (no protection board, no measurement)

- On Dec 5 the pack ran down to 4.8 V under load: **cell 1 read 2.2 V, cell 2 3.55 V**. The pack voltage hid how far the weaker cell had dropped. Nothing on the robot prevents this, so it is checked by hand.
- **Before and after every session,** measure each cell with the multimeter. Recharge when the pack is about **7.0 V** or any cell is below **3.5 V**. Never run a cell below **3.0 V**.
- Charge in the **XTAR MC2 Plus** (independent channels, both bays at once is fine). **Never charge the two cells in series as a pack.**
- Cell 1 was over-discharged: charge it while someone is watching, and check it again after 24 h. If it drops by more than ~0.1 V, replace it.
- The battery connector (DC jack) had a loose contact that caused resets and frozen runs on Dec 5: it must be secured before the final tests.

---

## If time runs short

**Already cut:** sidestep, battery measurement. **Still in the plan; cut if needed (decide by Dec 8):** e-stop sense (the hardware cut still works without it), the full failure flows, the loading timers, the queue page, event-log persistence, login lockout. Anything cut goes into the report as a limitation or future work, not as working.

---

## Risks to manage

- **You're the only one who knows the firmware.** Commit often; walk Talal through the structure when merging.
- **Junction turning isn't implemented yet,** and the schedule now ends on Dec 10. Steps 4–6 are the critical path.
- **Battery:** no protection and no measurement; a cell was already over-discharged once. Follow "Battery handling".
- **Loose power connections** produced resets that looked like firmware faults. Secure them before the final tests.
- **Integration week is tight.** Hold Talal to the agreed class shape so merging is plugging in, not rewriting.

---

## Instructions for your AI assistant

> You are helping Mohammed, the team lead and firmware developer of a student delivery robot: ESP32 DevKit V1 (classic ESP32, ESP-WROOM-32, 30-pin) running FreeRTOS, 4 TT motors with mecanum wheels on 2 L298N drivers (ENA/ENB jumpers on, PWM on the IN pins), 3 KY-033 IR line sensors 20.1 mm apart, 17 mm above the floor, on a line about 14 mm wide (narrower than the sensor spacing, so drift reads 100/001/000 and never a false branch), an HC-SR04 on an SG90 servo, facing forward while driving (obstacle behaviour is stop and wait; the sidestep is cut), a locked compartment with keypad/LCD/servo latch, and a laptop website over the ESP32's own Wi-Fi access point. Line following uses mecanum strafing (slide sideways while driving forward) with a straight bias and a counter-slide brake; step 1 (Motion) is frozen with BASE_SPEED 100, STRAFE 50, STRAIGHT_BIAS 4, BRAKE_MS 60, EVENT_CONFIRM 2, LOST_MS 800, and these tuned values must not be changed. The demo route is a station, two junctions (J1 right to Room A, J2 left to Room B) and a right-hand corner to Room C; with 3 sensors the reported side of a junction is not reliable, so the route table counts events. The firmware is procedural (structs + functions, one module per subsystem in Firmware/lib/), not classes; only Talal's CommLink and Compartment are classes. FreeRTOS tools in use: pinned tasks, queues, mutexes, binary semaphores; not task notifications or software timers (timeouts use tick-count deadlines). Pins (ESP32 DevKit V1): motors A (front-right) 27/26, B (front-left) 12/13, C (rear-right) 2/4, D (rear-left) 16/17 (first pin = forward); IR left, centre, right 34, 39, 36; HC-SR04 TRIG 33 / ECHO 35; I²C 21/22; ultrasonic servo 32; latch servo 23; e-stop sense 15; free 5, 14, 18, 19, 25. There is no battery measurement (cut). Never use 1, 3 (USB serial) or 6–11 (flash). GPIO 12 must stay low at boot; 5, 14, 15 toggle at boot. PlatformIO board: esp32doit-devkit-v1, Arduino-ESP32 core 3.x. Talal's bench board is an ESP32-S3, so his classes take pins as parameters. Deadlines: presentation and report both Dec 10, and the presentation results must match the report. Flag anything that would change pins, the message format, class interfaces or the schedule, since those affect his teammates. Firmware is built one subsystem at a time per the "Implementation plan": write only the current step's scaffolding, leave the logic marked TODO for Mohammed, review his code when asked, and never jump ahead to later steps. Treat the attached Requirement Documentation as the project scope: do not add features that are not in it, and treat its Optional Features as out of scope. Where it conflicts with this brief, follow this brief. When Mohammed is stuck or unsure what to do next, find where he is in the task table, give him the next single step, and tell him how to check that it worked before moving on.
