# Mohammed: Firmware, Integration & Lead Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** Everything the robot decides and does on its own (FreeRTOS, line following, state machine), merging the team's work, and running the project.

_Updated Dec 1, 2026 (afternoon)._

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
- Item sensor: **IR proximity module** (proposed, to be confirmed)
- Side clearance for sidestepping: **HC-SR04 on a second SG90 servo**. **The VL53L0X sensors are dropped.**
- IR line sensors: **KY-033 TCRT5000 single-channel modules**, **3 fitted, 20.1 mm apart centre-to-centre, 17 mm above the floor, on 20.3 mm tape** (see "Track and line following"; Jaafer's test detects the line). The junction test (20 passes per junction) decides whether 3 are enough; the chassis is widened for 5 only if 3 fail.
- **Demo route simplified:** station, J1 (Room A, right), J2 (Room B, left), then a right-hand corner to Room C. No "+" junctions. Room C is reached through the corner, not straight down the corridor.
- Motors: **ENA/ENB jumpers ON**, speed by PWM on the IN pins; motors powered straight from the battery through the L298Ns
- Power: **MP1584EN 5 V buck** for the ESP32, servos and sensors; **T5A slow-blow fuse**; **KCD1 rocker switch, 6 A** as the e-stop (motor power only)
- Battery: 2× ALZAK 18650 1300 mAh 5C (2S), no protection board; cells charged one at a time out of the holder
- Keypad, door sensor, item sensor and buzzer go through **PCF8574 I²C expanders** (the ESP32 has almost no free pins)
- Out of scope: sleep mode (conflicts with the always-on access point; listed as future work)
- Optional, recommended: 2S BMS protection board
- Still open: what happens if the door closes with no item (UC-04), and the minimum item size (NFR-13)

---

## Deadlines

|Date|What|
|---|---|
|**Dec 10**|Presentation|
|**Dec 13**|Report due|

The instructor's condition: **the results in the presentation must not differ from those in the report.** So freeze the scope before the final tests (suggested: feature freeze Dec 6, final tests and recorded results Dec 7–9), and report only those numbers. Anything that didn't make it goes under limitations or future work.

---

## Your tasks

|Task|Done when|Status|
|---|---|---|
|Run the kick-off meeting. Hand Jaafer the parts and Talal your NodeMCU-32S.|Chassis, message format and class shape agreed|Done|
|Draw the track and send it to Jaafer.|Track drawing sent|Drawn (demo track + route table); confirm sent|
|Receive the robot from Jaafer (after his IR line test).|Robot in hand|Dec 2|
|Firmware, built one subsystem at a time (see "Implementation plan"): Motion, Safety, Motion + Safety, Motion ↔ Delivery, Delivery state machine. Logic checks in Wokwi.|Steps 1–5 each pass their Wokwi check|Step 1 starting (non-RTOS line test works)|
|Line following + tuning on the floor, room and station marks, obstacle stop. Run the junction test with Jaafer (3 vs 5 IR) and the low-speed test.|Robot follows the demo track, stops at every junction and mark, and passes 19 of 20 per junction||
|Joint session with Jaafer: mount the compartment.|Compartment on the robot||
|Merge Talal's `CommLink` and `Compartment`. Delivery state machine (dispatch → drive → arrive → PIN → return). Essential failures: obstacle, wrong PIN, link lost → return to station. Joint tests with Jaafer.|Full delivery works end to end||
|Buffer: remaining failure flows, bug fixes, rehearsal.|Demo ready||
|Objectives + questions, research plan, design (FreeRTOS, API table, state machine, algorithm), firmware implementation, simulation; assemble the final report.|Submitted||

---

## Requirements you own

|Requirement|Your part|
|---|---|
|FR-14–18, NFR-03, NFR-10|Line following, junctions, route table, arrival, return, line loss (UC-06, UC-09)|
|FR-19–22, NFR-04|Obstacle stop, sidestep, fallback, blocked route (UC-07)|
|FR-08, FR-09, FR-11, FR-26–29, NFR-05|All timers and the delivery state machine: loading, re-lock, interlock, collection, no response, door left open|
|FR-23, FR-25|Buzzer on arrival; acting on wrong-PIN lockout (return to station)|
|FR-37, FR-38|Firmware side: e-stop fault state; return to station on link loss|
|NFR-01, NFR-08, NFR-16|FreeRTOS tasks and classes; never move with the compartment open|
|NFR-09|Reliability tests (with Jaafer)|

**Open decisions to settle:** door closed with no item (UC-04), minimum item size (NFR-13), 2S BMS protection board (optional).

**Documents:** the Requirement Documentation is updated (route, IR spacing, tape width, buzzer wiring, FR-33). Still to redraw: the block-and-task diagram and the class diagram (Figma Make prompts in `docs/figma-prompts.md`).

---

## What you owe the others

|What|To|
|---|---|
|Track drawing (dimensions, junction spacing, tape width, mark width ≥ 8 cm)|Jaafer|
|Drift test with Jaafer: slowly push the robot off a straight line both ways and log the readings (does 011/110 appear?)|Jaafer|
|Updated plan and dates whenever something changes|Both|

---

## Track and line following

- Tape **20.3 mm**; sensors **20.1 mm** apart centre-to-centre; **17 mm** above the floor.
- ⚠ **The spacing is slightly smaller than the tape**, so the original guarantee (a straight line only reads 010, 100 or 001) no longer holds: while drifting, the centre and an outer sensor can both see the tape for a moment and read 011/110, which looks like a branch. The 2-read confirmation below filters short blips; the drift test and the junction test decide whether that is enough. If not: lengthen the event confirmation, or respace the outer sensors to ~28 mm.
- ⚠ **17 mm is above the TCRT5000's rated sensing range (about 15 mm)**: the sensing spot is wider and the signal weaker. It works in Jaafer's test; if readings are unreliable on the floor, lower the bar to roughly 5–10 mm and re-tune the module potentiometers.
- Room and station marks **≥ 8 cm wide**, so all three sensors cross them.

|L C R|Meaning|Action|
|---|---|---|
|010|Centred|Straight|
|100 / 001|Drifted (line under left / right sensor)|Steer left / right|
|000|Off the line (with this spacing there is no gap between sensors, so 000 should be rare on a straight)|Keep the last steering; **line lost** only if it lasts longer than a timeout (~300 ms, tune)|
|011 / 110|Real right / left branch or corner|Event to Delivery|
|111|Room or station mark (or a T met from its stem on the way back)|Event to Delivery|

- Confirm events on 2 consecutive reads before acting.
- Ignore the station mark at departure until the robot has left it.
- The route table (event count), not the pattern alone, decides what each event means: J1 and the corner both read 011.
- **Return trips:** coming back from Room A or B, the robot meets the main corridor head-on as a T and reads **111**, the same as a room or station mark. The return route table must list that T explicitly (e.g. B → station: T 111 = turn right, J1 110 = straight, 111 = station stop).

---

## Implementation plan

Each subsystem is built and tested **in isolation**, as its own file in `src/` (the "Build Active File" task compiles one file), and only combined once it works.

|Step|Subsystem|What's in the file|Wokwi check|
|---|---|---|---|
|1|**Motion alone**|One task on core 1 with `vTaskDelayUntil` every 10 ms: read IR, steer, detect events and print them. No queues, no other tasks.|Switch patterns give the right motor LEDs; each event prints **once** when it appears, not every cycle while it holds|
|2|**Safety alone**|Ultrasonic + e-stop task; a binary semaphore wakes a dummy task that prints `STOP`|Distance < 20 cm or e-stop off → `STOP` within one cycle|
|3|**Motion + Safety**|Steps 1 and 2 joined: stop semaphore + stop flags|Motor LEDs go off on obstacle and resume when it clears|
|4|**Motion ↔ Delivery**|Event and command queues; Delivery holds only the route table and sends turn / straight / stop|The event sequence for Rooms A, B and C produces the commands in the route table|
|5|**Delivery state machine**|States and tick-count timeouts; compartment and comm stubbed with switches|Normal, no response, wrong PIN and link lost each reach the right state|
|6|**Integration**|Talal's `CommLink` and `Compartment` replace the stubs|End-to-end delivery|

**Who writes what:**

- **AI (Claude Code):** only the current step's scaffolding: pins, task creation, and the queue or semaphore that step introduces. It builds the code to confirm it compiles and commits after each step.
- **Mohammed:** the current step's logic, marked TODO (Motion's loop, route table, Delivery's state machine, timeout checks).
- **AI reviews** Mohammed's logic before moving to the next step. It never jumps ahead or fills in the TODOs.

**Tools:** firmware work in Claude Code on the repo (this brief is in the repo as `Mohamed Tasks.md`; it is not loaded automatically, so start each Claude Code session by telling it to read this file and the Requirement Documentation); concepts, design decisions that affect teammates, and the report in the project chat. Wokwi runs are done by Mohammed in VS Code.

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
    
- **Timeouts** (loading, re-lock, receiver, collection, obstacle wait, rejoin, blocked path, heartbeat): tick-count deadlines checked by the task that owns them; Delivery waits on its queue with a short timeout (~100 ms) so it wakes to check them.
    
- **I²C:** call `Wire.begin(21, 22)` once; pass `Wire` and one `i2cMutex` to every class that uses the bus (Talal's `Compartment`, the door/item/buzzer expander).
    
- **PWM:** the classic ESP32 has 16 LEDC channels. ENA/ENB jumpers are ON, so each motor uses 2 PWM pins (forward: IN1 = PWM, IN2 = LOW; reverse: swapped) → 8; servos 2 (latch, ultrasonic) → 10 total. Motors ~1–20 kHz and servos 50 Hz on separate LEDC timers.
    
- **IR:** poll the IR pins in the Motion task; no interrupts on GPIO 36/39 (they can glitch while Wi-Fi is active). Keep IR on direct GPIO, never on the I²C expander.
    
- **Ultrasonic servo:** fixed forward while driving (15–20 readings per second for NFR-04). Sweep left/right only when stopped (UC-07 side-clearance check). During a sidestep, point it in the direction of travel; pass the obstacle with a timed forward leg, then stop and look toward the line before stepping back.
    
- **Servos:** attach them only after Wi-Fi is up, and never move both at once (shared 5 V buck, about 2 A continuous).
    
- **No separate UI task:** the keypad, LCD and buzzer belong to Talal's `Compartment` class, which Delivery calls on each wake (~100 ms, inside NFR-06's 500 ms). The older task diagram showed a UI task and keypad queue; this brief replaces it. Confirm with Talal.
    
- **Admin unlock override (FR-33):** accepted only while the robot is stopped; if the command arrives while moving, stop first, then unlock (NFR-08).
    
- **Battery:** calibrate the ADC (GPIO 34, 10k/3.3k divider) against the multimeter (NFR-11: within 10%); stop and alert below about 6.4 V, since the cells have no protection board.
    
- **E-stop sense:** GPIO 15, high = released.
    
- **Boot:** GPIO 12 must stay low at boot and GPIO 2 low while uploading (both are motor pins); reset and upload test with drivers powered and wheels off the ground. If flashing fails once the drivers are wired, check these two first.
    
- **Buzzer on the PCF8574:** the expander sinks ~25 mA but sources only ~0.1 mA, so wire the buzzer + to 5 V and − to the pin (LOW = on), or use an NPN transistor. Tell Jaafer before it is soldered.
    
- **Hardware checks on the robot:** KY-033 modules powered from 3.3 V (at 5 V their outputs exceed the ESP32 input limit); HC-SR04 ECHO through a 5 V → 3.3 V divider before GPIO 35.
    
- **Toolchain:** PlatformIO board `esp32doit-devkit-v1`, Arduino-ESP32 core 3.x (3.3.12): `analogWrite` / `ledcAttach` API, not the 2.x `ledcSetup`.
    
- **Libraries:** same `lib_deps` list and versions as Talal's bench project.
    
- **Wokwi:** part type `wokwi-esp32-devkit-v1`; serial wired to `esp:TX0` / `esp:RX0`; end prints with `\r\n`. Keep screenshots of each scenario: **simulation files and screenshots are required deliverables.**
    

---

## If time runs short

Cut in this order: sidestep (stop and wait instead), queue page, event-log persistence, login lockout. Anything cut goes into the report as a limitation or future work, not as working.

---

## Risks to manage

- **You're the only one who knows the firmware.** Commit often; walk Talal through the structure when merging.
- **Integration week is tight.** Hold Talal to the agreed class shape so merging is plugging in, not rewriting.
- **Lead work eats build time.** Keep check-ins short and at fixed points.
- **The 3-sensor junction test is the one item that can force a chassis change.** Run it, plus the drift test, as soon as the taped route is ready.
- **Schedule:** robot on Dec 2, feature freeze Dec 6. Decide by **Dec 4** whether sidestep stays in (it is first on the cut list).

---

## Instructions for your AI assistant

> You are helping Mohammed, the team lead and firmware developer of a student delivery robot: ESP32 DevKit V1 (classic ESP32, ESP-WROOM-32, 30-pin) running FreeRTOS, 4 TT motors with mecanum wheels on 2 L298N drivers (ENA/ENB jumpers on, PWM on the IN pins), 3 KY-033 IR line sensors 20.1 mm apart, 17 mm above the floor, on 20.3 mm tape (spacing is slightly less than the tape, so drift can briefly read 011/110 and events need confirmation; 5 sensors only if the junction test fails), HC-SR04 on an SG90 servo for forward and side sensing, a locked compartment with keypad/LCD/servo latch, and a laptop website over the ESP32's own Wi-Fi access point. The demo route is a station, two junctions (J1 right to Room A, J2 left to Room B) and a right-hand corner to Room C; patterns: 010 straight, 100/001 steer, 000 keep last steering until a line-lost timeout, 011/110 branch or corner, 111 room/station mark. His scope is the FreeRTOS architecture, line following, junction/route logic, the delivery state machine, integration of teammates' CommLink and Compartment classes, Wokwi simulation, planning, and the report. FreeRTOS tools in use: pinned tasks, queues, mutexes, binary semaphores; not task notifications or software timers (timeouts use tick-count deadlines). Pins (ESP32 DevKit V1): motors A (front-right) 12/13, B (front-left) 27/26, C (rear-right) 2/4, D (rear-left) 16/17 (first pin = forward); IR S1–S5 19, 18, 39, 36, 25 (3-sensor setup, left to right: 18, 39, 36); HC-SR04 TRIG 33 / ECHO 35; I²C 21/22; ultrasonic servo 32; latch servo 23; battery ADC 34; e-stop sense 15; spare 14, 5. Never use 1, 3 (USB serial) or 6–11 (flash). GPIO 12 must stay low at boot; 5, 14, 15 toggle at boot. PlatformIO board: esp32doit-devkit-v1, Arduino-ESP32 core 3.x. Talal develops on a NodeMCU-32S (I²C 21/22, servo 4), so his classes take pins as parameters. Builds use PlatformIO with a "Build Active File" task; simulation in Wokwi for VS Code. Deadlines: presentation Dec 10, report Dec 13, and presentation results must match the report. Flag anything that would change pins, the message format, class interfaces or the schedule, since those affect his teammates. Firmware is built one subsystem at a time per the "Implementation plan": write only the current step's scaffolding, leave the logic marked TODO for Mohammed, review his code when asked, and never jump ahead to later steps. Treat the attached Requirement Documentation as the project scope: do not add features that are not in it, and treat its Optional Features as out of scope. Where it conflicts with this brief, follow this brief. When Mohammed is stuck or unsure what to do next, find where he is in the task table, give him the next single step, and tell him how to check that it worked before moving on.