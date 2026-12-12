# Jaafer: Hardware Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** You built the physical robot: chassis, wiring, power, 3D-printed parts. Mohammed and Talal program it. From Dec 10 your job is the hardware sections of the report and answering hardware questions.

_Updated Dec 12, 2026._

---

## Read this together with the Requirement Documentation

Give your AI **both files**: this brief and the `Requirement Documentation`.

- The requirements document describes the full design. Its "Scope status" table and _Prototype_ notes say what the prototype actually has. This brief says **which part is yours**.
- Where the two differ, **this brief wins**: it contains newer decisions.
- Everything under "Optional Features" in the requirements document is **out of scope**.

**The robot as built (Dec 12)**

- Board: **ESP32 DevKit V1** (classic ESP32, ESP-WROOM-32, 30-pin). Not an ESP32-S3.
- 4 TT motors with mecanum wheels on **2 L298N drivers**, ENA/ENB jumpers ON, motors straight from the battery. Motor wire joints re-soldered on Dec 10 (FR and FL joints were faulty). FR and RL come from one supplier, FL and RR from another; the firmware compensates.
- **3 KY-033 IR sensors** on a front bracket, 20.1 mm apart, 17 mm above the floor, powered from 3.3 V.
- **HC-SR04 fixed facing forward** at the front of the second layer, powered from **3.3 V**, wired straight to GPIO 33 / 35 (no divider needed at 3.3 V). **The ultrasonic servo was dropped** (Dec 10): the compartment leaves no room to sweep.
- **Second layer** on four supports; the front holds the ultrasonic sensor, the rest is the **compartment**. The **batteries and Talal's PCB sit inside the compartment**, with wires through holes underneath, so no wires show when it is closed.
- **Talal's compartment PCB** (soldered Dec 8): 4×4 keypad through a PCF8574 (0x20), 16×2 I²C LCD through a BSS138 level shifter, SG90 latch servo on **GPIO 32**, active buzzer on **GPIO 25**.
- Power: **2× ALZAK 18650 1300 mAh** (2S), **MP1584EN 5 V buck** for the ESP32, servo and sensors. **No BMS, no battery measurement.**
- **Dropped on Dec 10: fuse + fuse holder, main switch and e-stop switch.** No power problems were seen in testing. **They must not appear in the report as fitted**; mention them only as future work.
- **Also not fitted:** door sensor, item sensor, gyro (GY-521), ultrasonic servo.
- **Demo track:** Talal's printed banner (wider than 120 cm, 2 m long, 14–15 mm lines).

**Deadline:** report and demo on **Sunday Dec 13**.

---

## Your tasks

|#|Task|Done when|Status|
|---|---|---|---|
|1|Chassis, motors, mecanum wheels, IR bracket, wiring|Robot drives and follows the line|Done|
|2|Re-solder the motor wire joints|No loose motor joints|Done (Dec 10)|
|3|Second layer, ultrasonic mount, compartment; connect Talal's PCB|Printed and wired|Done (Talal's PCB wired Dec 12)|
|4|Print the **thinner support** (the fourth one didn't fit) and the compartment's **top door**|Second layer sits flat; compartment closes|Confirm with Mohammed if not done|
|5|**Report:** hardware, power and mechanical sections, the BOM, and **the hardware problems you faced and how you fixed them**|Written in Overleaf (Talal coordinates)|By Dec 13|
|6|Answer hardware questions from Mohammed and Talal; attend the code walkthrough|You can explain the wiring and the parts to the instructor|Dec 12–13|

**Hardware problems worth writing up** (you know the details best): the loose battery DC jack that reset the robot (Dec 5); the over-discharged cell (2.2 V); weak right-side wheels and the loose front-right mount (Dec 2); the faulty FR and FL motor joints (Dec 9–10); the two motor suppliers with different stiffness; the IR sensor height and spacing versus the tape width; the support that didn't fit.

---

## Wiring (as built)

**Power**

```
Battery + ─┬→ L298N front (12V input) ─→ motors FR, FL
           ├→ L298N rear  (12V input) ─→ motors RR, RL
           └→ MP1584EN buck (5.0 V) ─┬→ ESP32 (VIN)
                                     └→ Talal's PCB (latch servo, keypad expander, LCD behind the level shifter)
IR sensors and HC-SR04 on the ESP32's 3.3 V. All grounds joined.
```

- The L298N 5 V terminal is not used; the ESP32 is powered from the buck.
- There is no fuse, main switch or e-stop: to switch the robot off, take the cells out.

**Signal pins (ESP32 DevKit V1)**

Motor names: **A** = front-right (FR), **B** = front-left (FL), **C** = rear-right (RR), **D** = rear-left (RL). The front L298N drives A and B; the rear L298N drives C and D.

|Part|GPIO|
|---|---|
|Motor A (front-right) forward / reverse|27 / 26|
|Motor B (front-left) forward / reverse|12 / 13|
|Motor C (rear-right) forward / reverse|4 / 2|
|Motor D (rear-left) forward / reverse|17 / 16|
|ENA / ENB (both drivers)|Jumpers ON, no wires|
|IR sensors left, centre, right|34, 39, 36|
|HC-SR04 TRIG / ECHO|33 / 35|
|I²C SDA / SCL (Talal's PCB)|21 / 22|
|Latch servo|32|
|Buzzer|25|
|Free|5, 14, 15, 18, 19, 23|

**Fix the pin sheet** (`Hardware/Wiring.xlsx`) to match this table if it still shows GPIO 23 for the latch, GPIO 15 for the e-stop, a battery-sense row or the ultrasonic servo. Use the same table in the report.

---

## Battery handling (no protection board, no measurement)

- **Before and after every session,** measure each cell with the multimeter. Recharge when the pack is about **7.0 V** or any cell is below **3.5 V**. Never let a cell go below **3.0 V**.
- Charge the cells **out of the robot in the XTAR MC2 Plus**. **Never charge the two cells in series as a pack.**
- With no main switch, **take the cells out when the robot is parked**: the ESP32, buck and drivers keep draining them.

---

## Tests

|#|Test|Status|
|---|---|---|
|T1|Short and ground check after every rewire|Every rewire|
|T2|Mecanum rollers form an X|Passed|
|T3|Junction test (3 IR, 20 passes per junction, with Mohammed)|24/24 in the step-1 batch; final numbers Dec 12|
|T4|Boot test (reset with drivers powered, wheels off the ground: no wheel twitches)|Confirm|
|T6|Low-speed test with the battery and a 500 g item|Dec 12 if time allows|
|T7|Battery runtime (≥ 30 min or 10 deliveries)|Dec 12 if time allows|

T5 (e-stop) is gone with the e-stop.

---

## Requirements you own

|Requirement|Your part|
|---|---|
|NFR-01, NFR-02|Physical prototype|
|NFR-11|Battery pack and runtime (no measurement)|
|NFR-12|Robot carries at least 500 g|
|FR-23|Buzzer where the receiver can hear it|
|NFR-09, NFR-10|Helping record the reliability and stopping tests|

FR-37 (e-stop), FR-10 (item sensor) and FR-28 (door sensor) are cut.

---

## BOM for the report

Board "ESP32 DevKit V1" (not S3), 4× "TT gear motor", 4× mecanum wheels, 2× L298N, 3× "KY-033 TCRT5000" (plus spares), HC-SR04, SG90 servo (latch), 4×4 keypad, LCD 1602 with I²C backpack, PCF8574 expander, BSS138 4-channel level converter, active buzzer, Talal's PCB, 2× "ALZAK 18650 1300 mAh 5C" in a 2S holder, "MP1584EN" buck, "XTAR MC2 Plus" charger, 3D-printed chassis plate, second layer and compartment, standoffs, wire, connectors, demo banner.
**Leave out:** fuse and holder, KCD1 switches, BMS, battery-sense resistors, VL53L0X, ultrasonic servo, door and item sensors, GY-521.

**Files:** STL/CAD files, photos and the BOM in the repo under `Hardware/`, or send them to Mohammed.

---

## Not your job

Firmware, the website, changing pins or the track. If something forces a change to any of these, tell Mohammed first.

---

## Instructions for your AI assistant

> You are helping Jaafer document the hardware of a student delivery robot for the report due Sunday Dec 13. The robot as built: ESP32 DevKit V1 (classic ESP32, not an S3); 4 TT motors with mecanum wheels on 2 L298N drivers (ENA/ENB jumpers on, motors straight from the battery); 3 KY-033 IR modules on GPIO 34, 39, 36, 20.1 mm apart, 17 mm above the floor, 3.3 V; HC-SR04 fixed facing forward on GPIO 33/35 at 3.3 V; a 3D-printed second layer whose rear is a compartment holding the 2S 18650 pack (2× ALZAK 1300 mAh, no protection board, no measurement) and Talal's PCB (PCF8574 keypad at 0x20, 16×2 I²C LCD behind a BSS138 level shifter, SG90 latch servo on GPIO 32, buzzer on GPIO 25); an MP1584EN 5 V buck for the electronics. The following were dropped and must not be described as fitted: fuse and fuse holder, main switch, emergency stop switch, ultrasonic servo, door sensor, item sensor, gyro, battery measurement. Help him write clear hardware, power and mechanical sections, a BOM, and a section on the hardware problems he faced and how they were fixed. Keep answers practical; he is comfortable with PCBs and 3D printing but less with programming and Git. Do not change pins or the track. Do not write firmware or website code. Treat the attached Requirement Documentation as the full design and its Scope status table and Prototype notes as what was built; where it conflicts with this brief, follow this brief.
