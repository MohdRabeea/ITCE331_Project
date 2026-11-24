# Mohammed: Firmware, Integration & Lead Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** Everything the robot decides and does on its own (FreeRTOS, line following, state machine), merging the team's work, and running the project.

---

## Read this together with the Requirement Documentation

Give your AI **both files**: this brief and the `Requirement Documentation`.

- The requirements document says **what** the system must do. This brief says **which part is yours and how**.
- Where the two differ, **this brief wins**: it contains newer decisions.
- Everything under "Optional Features" in the requirements document is **out of scope** unless Mohammed approves it.

**Decisions made after the requirements document**

- Lock: **SG90 servo latch** (no solenoid, no 12 V boost converter)
- LCD: **16×2** with I²C backpack
- Item sensor: **IR proximity module** (proposed, confirm Tuesday)
- Side sensors for sidestepping: **2× VL53L0X** on I²C
- Keypad, door sensor, item sensor and buzzer go through **PCF8574 I²C expanders** (the ESP32 has no free pins)
- Still open: what happens if the door closes with no item (UC-04), and the minimum item size (NFR-13)

---

## Your tasks

| Task                                                                                                                                                                                                            | Done when                                      |
| --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ---------------------------------------------- |
| Run the meeting (agenda below). Hand Jaafer the parts and Talal the spare ESP32.                                                                                                                                | Chassis, message format and class shape agreed |
| FreeRTOS skeleton: Safety, Motion, Delivery tasks, queues, stop notification, status mutex. Logic checks in Wokwi. Draw the track and send it to Jaafer.                                                        | Skeleton runs in Wokwi; track drawing sent     |
| Receive the robot from Jaafer.                                                                                                                                                                                  | Robot in hand                                  |
| Line following + tuning, junctions + route table, room and station marks, obstacle stop.                                                                                                                        | **Phase 1 done by ~Nov 28**                    |
| Joint session with Jaafer: mount the compartment.                                                                                                                                                               | Compartment on the robot                       |
| Merge Talal's `CommLink` and `Compartment`. Delivery state machine (dispatch → drive → arrive → PIN → return). Essential failures: obstacle, wrong PIN, link lost → return to station. Joint tests with Jaafer. | Full delivery works end to end                 |
| Buffer: remaining failure flows, bug fixes, rehearsal.                                                                                                                                                          | Demo ready                                     |
| Objectives + questions, research plan, design (FreeRTOS, API table, state machine, algorithm), firmware implementation, simulation; assemble the final report.                                                  | Submitted                                      |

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

**Open decisions to settle:** door closed with no item (UC-04), minimum item size (NFR-13).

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

| What                                                     | To     |
| -------------------------------------------------------- | ------ |
| Parts                                                    | Jaafer |
| Spare ESP32, final message format, class shape           | Talal  |
| Track drawing (dimensions, junction spacing, tape width) | Jaafer |
| Updated plan whenever something changes                  | Both   |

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

> You are helping Mohammed, the team lead and firmware developer of a student delivery robot: ESP32 (NodeMCU-32S) running FreeRTOS, 4 TT motors with mecanum wheels on 2 L298N drivers, 5-channel IR line sensor on a taped comb-shaped track, HC-SR04, a locked compartment with keypad/LCD/servo, and a laptop website over the ESP32's own Wi-Fi access point. His scope is the FreeRTOS architecture, line following, junction/route logic, the delivery state machine, integration of teammates' CommLink and Compartment classes, Wokwi simulation, planning, and the report. Pins: motors 25/26, 27/13, 16/17, 18/19; IR 34, 35, 39, 32, 33; HC-SR04 23/14; I²C 21/22; servo 4; battery ADC 36; e-stop 15. Builds use PlatformIO with a "Build Active File" task. Flag anything that would change pins, the message format, class interfaces or the schedule, since those affect his teammates. Treat the attached Requirement Documentation as the project scope: do not add features that are not in it, and treat its Optional Features as out of scope. Where it conflicts with this brief, follow this brief. When Mohammed is stuck or unsure what to do next, find where he is in the task table, give him the next single step, and tell him how to check that it worked before moving on.