# Mohammed: Firmware, Integration & Lead Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** Everything the robot decides and does on its own (FreeRTOS, line following, state machine), merging the team's work, and running the project.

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
- Item sensor: **IR proximity module** (proposed, confirm Tuesday)
- Side clearance for sidestepping: **HC-SR04 on a second SG90 servo**. **The VL53L0X sensors are dropped.**
- IR line sensors: **KY-033 TCRT5000 single-channel modules**, 3 fitted now; the junction test (20 passes per junction) decides whether 3 or 5 are used
- Motors: **ENA/ENB jumpers ON**, speed by PWM on the IN pins; motors powered straight from the battery through the L298Ns
- Power: **MP1584EN 5 V buck** for the ESP32, servos and sensors; **T5A slow-blow fuse**; **KCD1 rocker switch, 6 A** as the e-stop (motor power only)
- Battery: 2× ALZAK 18650 1300 mAh 5C (2S), no protection board; cells charged one at a time out of the holder
- Keypad, door sensor, item sensor and buzzer go through **PCF8574 I²C expanders** (the ESP32 has almost no free pins)
- Out of scope: sleep mode (conflicts with the always-on access point; listed as future work)
- Optional, recommended: 2S BMS protection board
- Still open: what happens if the door closes with no item (UC-04), and the minimum item size (NFR-13)

---

## Your tasks

|When|Task|Done when|
|---|---|---|
|**Tue Nov 17**|Run the meeting (agenda below). Hand Jaafer the parts and Talal your NodeMCU-32S (the robot uses Jaafer's ESP32 DevKit V1).|Chassis, message format and class shape agreed|
|**Nov 17–23**|FreeRTOS skeleton: Safety, Motion, Delivery tasks, queues, stop notification, status mutex. Logic checks in Wokwi. Draw the track and send it to Jaafer.|Skeleton runs in Wokwi; track drawing sent|
|**~Nov 23**|Receive the robot from Jaafer.|Robot in hand|
|**Nov 24–30** (24 = midterm)|Line following + tuning, junctions + route table, room and station marks, obstacle stop. Run the junction test with Jaafer (3 vs 5 IR) and the low-speed test.|**Phase 1 done by ~Nov 28**|
|**~Nov 30**|Joint session with Jaafer: mount the compartment.|Compartment on the robot|
|**Dec 1–8** (7 = quiz)|Merge Talal's `CommLink` and `Compartment`. Delivery state machine (dispatch → drive → arrive → PIN → return). Essential failures: obstacle, wrong PIN, link lost → return to station. Joint tests with Jaafer.|Full delivery works end to end|
|**Dec 9–15**|Buffer: remaining failure flows, bug fixes, rehearsal.|Demo ready|
|**Report**|Objectives + questions, research plan, design (FreeRTOS, API table, state machine, algorithm), firmware implementation, simulation; assemble the final report.|Submitted|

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

---

## Tuesday meeting agenda (~1 hour)

1. **Chassis:** review against the checklist → yes / no. If no design, use the kit chassis.
2. **Message format + class shape** with Talal (drafts in his brief) → write the final version to `docs/`.
3. **Parts:** what's arrived, what's missing, who orders. Confirm IR sensors: one 5-channel board or 5 modules?
4. **Hand over:** parts to Jaafer, spare ESP32 to Talal.
5. **Dates:** confirm handover ~Nov 23 and joint session ~Nov 30.
6. **GitHub:** one issue per task with owner and date.

---

## What you owe the others

|What|To|By|
|---|---|---|
|Parts|Jaafer|Nov 17|
|Spare ESP32, final message format, class shape|Talal|Nov 17|
|Track drawing (dimensions, junction spacing, tape width)|Jaafer|Nov 23|
|Updated plan whenever something changes|Both|Ongoing|

---

## Firmware structure

|Task|Priority|Core|Job|
|---|---|---|---|
|Safety|Highest|1|Obstacle, e-stop → notify Motion to stop|
|Motion|High|1|Line following, junctions, motors|
|Delivery|Medium|1|State machine, route table, Compartment|
|Comm|Low|0|`CommLink` (Talal's class)|

- Motion → Delivery: event queue (junction, mark, line lost).
- Delivery → Motion: command queue.
- Shared robot status behind a mutex.
- **I²C:** call `Wire.begin(21, 22)` once; pass `Wire` and one `i2cMutex` to every class that uses the bus (Talal's `Compartment`, the door/item/buzzer expander).
- **PWM:** the classic ESP32 has 16 LEDC channels. ENA/ENB jumpers are ON, so each motor uses 2 PWM pins (forward: IN1 = PWM, IN2 = LOW; reverse: swapped) → 8; servos 2 (latch, ultrasonic) → 10 total. Motors ~1–20 kHz and servos 50 Hz on separate LEDC timers.
- **IR:** poll the IR pins in the Motion task; no interrupts on GPIO 36/39 (they can glitch while Wi-Fi is active). Keep IR on direct GPIO, never on the I²C expander.
- **Ultrasonic servo:** fixed forward while driving (15–20 readings per second for NFR-04). Sweep left/right only when stopped (UC-07 side-clearance check). During a sidestep, point it in the direction of travel; pass the obstacle with a timed forward leg, then stop and look toward the line before stepping back.
- **Servos:** attach them only after Wi-Fi is up, and never move both at once (shared 5 V buck, about 2 A continuous).
- **Battery:** calibrate the ADC (GPIO 34, 10k/3.3k divider) against the multimeter (NFR-11: within 10%); stop and alert below about 6.4 V, since the cells have no protection board.
- **E-stop sense:** GPIO 15, high = released.
- **Boot:** GPIO 12 must stay low at boot; reset test with drivers powered and wheels off the ground.
- **Libraries:** same `lib_deps` list and versions as Talal's bench project.
- Keep Wokwi screenshots of each scenario: **simulation files and screenshots are required deliverables.**

---

## If time runs short

Cut in this order: sidestep (stop and wait instead), queue page, event-log persistence, login lockout. Decide by **Nov 28**: if Phase 1 isn't done, move the non-essential failure flows to Dec 9–15 immediately.

---

## Risks to manage

- **You're the only one who knows the firmware.** Commit often; walk Talal through the structure when merging.
- **Integration week is tight.** Hold Talal to the agreed class shape so merging is plugging in, not rewriting.
- **Lead work eats build time.** Keep check-ins short and at fixed points: Nov 17, ~Nov 23, ~Nov 30, Dec 8.

---

## Instructions for your AI assistant

> You are helping Mohammed, the team lead and firmware developer of a student delivery robot: ESP32 DevKit V1 (classic ESP32, ESP-WROOM-32, 30-pin) running FreeRTOS, 4 TT motors with mecanum wheels on 2 L298N drivers (ENA/ENB jumpers on, PWM on the IN pins), KY-033 IR line sensors (3, or 5 if the junction test fails) on a taped comb-shaped track, HC-SR04 on an SG90 servo for forward and side sensing, a locked compartment with keypad/LCD/servo latch, and a laptop website over the ESP32's own Wi-Fi access point. His scope is the FreeRTOS architecture, line following, junction/route logic, the delivery state machine, integration of teammates' CommLink and Compartment classes, Wokwi simulation, planning, and the report. Pins (ESP32 DevKit V1): motors A (front-right) 12/13, B (front-left) 27/26, C (rear-right) 2/4, D (rear-left) 16/17; IR S1–S5 19, 18, 39, 36, 25 (3-sensor setup: 18, 39, 36); HC-SR04 TRIG 33 / ECHO 35; I²C 21/22; ultrasonic servo 32; latch servo 23; battery ADC 34; e-stop sense 15; spare 14, 5. Never use 1, 3 (USB serial) or 6–11 (flash). GPIO 12 must stay low at boot; 5, 14, 15 toggle at boot. PlatformIO board: esp32doit-devkit-v1. Talal develops on a NodeMCU-32S (I²C 21/22, servo 4), so his classes take pins as parameters. Builds use PlatformIO with a "Build Active File" task. Flag anything that would change pins, the message format, class interfaces or the schedule, since those affect his teammates. Treat the attached Requirement Documentation as the project scope: do not add features that are not in it, and treat its Optional Features as out of scope. Where it conflicts with this brief, follow this brief. When Mohammed is stuck or unsure what to do next, find where he is in the task table, give him the next single step, and tell him how to check that it worked before moving on.