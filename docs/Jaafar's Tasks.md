# Jaafer: Hardware Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** You build the physical robot: chassis, wiring, power, 3D-printed parts. Mohammed and Talal program it.

_Updated Dec 6, 2026._

---

## Read this together with the Requirement Documentation

Give your AI **both files**: this brief and the `Requirement Documentation`.

- The requirements document says **what** the system must do. This brief says **which part is yours and how**.
- Where the two differ, **this brief wins**: it contains newer decisions.
- Everything under "Optional Features" in the requirements document is **out of scope** unless Mohammed approves it.

**Decisions made after the requirements document**

- Board: **ESP32 DevKit V1** (classic ESP32, ESP-WROOM-32, 30-pin). **Not** an ESP32-S3. The pin table below is for this board.
- Lock: **SG90 servo latch** (no solenoid, no 12 V boost converter)
- LCD: **16×2** with I²C backpack
- Item sensor: **IR proximity module** (FC-51, proposed)
- **Obstacles: stop and wait only. The sidestep was cut on Dec 6.** The HC-SR04 stays **on its SG90 servo mount** (GPIO 32), facing forward while driving. The VL53L0X sensors are dropped.
- IR line sensors: **3 KY-033 TCRT5000 modules** (left, centre, right), 20.1 mm apart, 17 mm above the floor. **3 are enough** (24 of 24 junctions in the last test batch); the extra modules are spares. The line tape is cut to **about 14 mm**.
- Motor control: **ENA/ENB jumpers ON**; speed is controlled by PWM on the IN pins (done in code).
- 5 V supply: **MP1584EN buck converter**. The breadboard power module (AMS1117) is **bench use only**, never on the robot and never for the motors.
- Motors are powered **straight from the battery** through the L298Ns. The L298N's own voltage drop leaves the motors at about 5–6 V.
- Battery: **2× ALZAK 18650 1300 mAh 5C** in a 2S holder, on the **upper deck**. **No BMS** (decided Dec 6). **No battery measurement** (cut Dec 6). See "Battery handling".
- Fuse: **F5AL250V** (owned, fast-acting 5 A) in an **inline 5×20 mm holder**.
- E-stop: **KCD1 rocker switch, 6 A**, labeled "STOP", cutting motor power only.
- Keypad, door sensor, item sensor and buzzer go through **PCF8574 I²C expanders** (the ESP32 has almost no free pins). Talal handed you his tested keypad/LCD parts on Dec 6.
- Out of scope: sleep mode (it conflicts with the always-on Wi-Fi access point), sidestep, battery measurement
- Still open: what happens if the door closes with no item (UC-04), and the minimum item size (NFR-13)

**Deadlines:** presentation and report both on **Dec 10**. Feature freeze at the end of **Dec 8**; final tests on **Dec 9**.

---

## Your tasks

|#|Task|Done when|Status|
|---|---|---|---|
|1|Finish the printed chassis and pass the checklist below. Order the parts in "Parts to order".|Checklist passed; parts ordered|Done|
|2|Mount the motors and mecanum wheels. Wire the power and the motors **following "Priority actions" below, in order**. Print and fit the hanging IR sensor bracket.|Robot drives; tests T1, T2, T4 passed|Robot drives and follows the line. Finish the remaining priority actions|
|3|**Hand the robot to Mohammed**. Measure the top deck first (you need it for the compartment and the battery).|Handover done|Done (Dec 2–3)|
|4|Build the second layer, the ultrasonic servo mount and the top battery mount. Design and print the compartment box. Prepare the servo latch, door sensor and item sensor.|Second layer and box printed|In progress|
|5|Joint session with Mohammed: mount the compartment and its sensors on the robot.|Compartment fixed on the robot|Before the Dec 8 freeze|
|6|Joint testing sessions with Mohammed: run the tests (T3, T5, T6, T7 and the reliability tests) and record the results. Take photos. Write the BOM.|Results table filled in|Dec 9|
|7|**Report:** Hardware, power and mechanical sections, plus the BOM.|Written in Overleaf (Talal coordinates the report)|By Dec 10|

---

## Priority actions (do in this order)

**1. Safety — do now**

|#|Action|Why|
|---|---|---|
|1|Insulate the bare battery-lead ends (tape or heat shrink). Connect the leads permanently to the fuse holder (soldered or screw terminal). From then on, remove the cells instead of disconnecting the wires|If the ends touch, it's a dead short on unprotected cells: fire or melted wires|
|2|**Secure the battery connector.** The DC jack has a loose contact: on Dec 5 it caused resets and runs where the motors stopped. Replace it with a screw terminal or fix it so it can't move|Loose power looks like a firmware fault and spoils test results|
|3|Fit the **F5AL250V fuse in its inline holder** and the main switch (≥ 6 A). Put the fuse as close to the battery as possible. If motor start-ups blow it, tell Mohammed (a T5A slow-blow is the fix)|The fuse blows before a short damages anything. The switch cuts all power when parked|
|4|Follow **"Battery handling"** below|There is no protection board and no measurement|

**2. Power rewiring**

|#|Action|Why|
|---|---|---|
|5|Motors off the breadboard power module. Feed the L298N "12V" terminals from battery → fuse → switch → e-stop|The module's AMS1117 can't supply the motors' 3–5 A startup current|
|6|Fit the **MP1584EN** buck. **Set it to 5.0 V with the multimeter before connecting anything.** It powers ESP32 VIN, both servos and the sensors|Enough headroom that servo spikes and Wi-Fi peaks don't reset the ESP32. Unadjusted modules can output too much voltage|
|7|Until the buck is fitted: ESP32 on USB, breadboard power module for one servo only|Keeps servo spikes from resetting the ESP32|
|8|E-stop: **KCD1 rocker switch, 6 A**, labeled "STOP", on the motor branch only. Sense wire to **GPIO 15** through a divider|Latching hardware cut of motor power (FR-37, NFR-08). The ESP32 stays on to report the fault|
|9|Capacitors: one 470–2200 µF, ≥16 V across the drivers' power input; one 100–1000 µF, ≥10 V across **each** servo's power wires. **The stripe marks −**|Local reservoirs that supply current spikes so the supply doesn't dip. A capacitor fitted backwards can burst|
|10|Join all grounds at a single point. Leave the L298N 5 V terminal unconnected. Use 18–22 AWG wire from the battery to the drivers|A shared ground makes the signals valid. The L298N regulator is weak and noisy. Thin wire drops voltage|

**3. Pins**

|#|Action|Status|
|---|---|---|
|11|ENA/ENB jumpers on both L298Ns, no EN wires|Done|
|12|Motor pins as in the table below (front-right on 27/26, front-left on 12/13)|Done|
|13|IR sensors: **left stays on GPIO 34** (battery sense was cut, so it no longer has to move to 18); centre 39, right 36; powered from 3.3 V|Done|
|14|New wiring: e-stop sense on **GPIO 15**, latch servo on **GPIO 23**. No battery-sense divider|To do|
|15|Confirm the HC-SR04 ECHO has a 1 kΩ + 2 kΩ divider before GPIO 35 (the 5 V echo damages the 3.3 V pin)|Confirm|
|16|Fix the pin sheet (`Hardware/Wiring.xlsx`): the "Motor names" table at the bottom still says motor A is on IN1/IN2, but A (front-right) is on the front driver's IN3/IN4 (GPIO 27/26) and B (front-left) on IN1/IN2 (GPIO 12/13). Remove the battery-sense row|To do|

---

## Battery handling (no protection board, no measurement)

- On Dec 5 the pack ran too low: **cell 1 read 2.2 V, cell 2 3.55 V**. The pack voltage hid how low the weaker cell was.
- **Before and after every session,** measure each cell with the multimeter (red on +, black on −). Recharge when the pack is about **7.0 V** or any cell is below **3.5 V**. Never let a cell go below **3.0 V**.
- Charge the cells **out of the holder in the XTAR MC2 Plus**. Its two bays are independent, so both cells can charge at the same time. **Never charge the two cells in series as a pack.**
- Cell 1 was over-discharged: charge it while someone is watching (stop if it gets warm, swells or smells), and measure it again after 24 h. If it drops by more than ~0.1 V, replace it.
- When the robot is parked, switch it off or take the cells out: the ESP32, buck and drivers keep draining the battery.

---

## Tests

|#|Test|How|Pass if|Status|
|---|---|---|---|---|
|T1|Short and ground check|Before every first power-on after rewiring: cells out, multimeter on continuity|No beep between battery + and −; every ground beeps to every other (ESP32, both L298Ns, buck, battery −)|Every rewire|
|T2|Mecanum pattern|Top-down photo of the wheels|Rollers form an **X** (front-left matches rear-right)|Passed (sideways sliding works)|
|T3|Junction test (3 IR)|On the demo track, 20 passes through each junction with 3 IR sensors (with Mohammed)|At least 19/20 correct and no false junctions|Last batch 24/24; formal 20-pass test on Dec 9|
|T4|Boot test|Reset the ESP32 with the drivers powered and the wheels off the ground|It boots and no wheel twitches (checks GPIO 12)|Confirm|
|T5|E-stop test|Switch the e-stop off while the wheels are driving|Motors stop; the ESP32 stays on and reports the fault|After e-stop wiring|
|T6|Low-speed test|Drive at the duty cycle for 0.2 m/s, carrying the battery and a 500 g item|No stutter or stall|Dec 9|
|T7|Battery runtime|Run deliveries on one charge|≥30 min or 10 deliveries (NFR-11)|Dec 9|

---

## Requirements you own

|Requirement|Your part|
|---|---|
|NFR-01, NFR-02|Physical prototype|
|NFR-08, FR-37|E-stop switch **cuts motor power in hardware** (wiring), test T5|
|NFR-11|Battery pack and runtime, test T7 (no battery measurement: cut)|
|NFR-12|Robot carries at least 500 g, test T6|
|FR-10, NFR-13|Item sensor mounted so it reliably sees the item|
|FR-23|Buzzer mounted where the receiver can hear it|
|NFR-09, NFR-10|Running and recording the reliability and stopping tests, including T3 (with Mohammed)|

---

## Chassis checklist (printed chassis)

- [x] **Mecanum rollers form an X when viewed from above** (Test T2)
- [ ] **Low-speed test** with the battery and a 500 g item (Test T6)
- [x] Rollers don't touch each other or the plate's cut-outs while spinning
- [x] **IR bracket** at the front; the sensors sit 17 mm above the floor and work at that height
- [ ] Ultrasonic sensor on its **servo mount**, facing forward by default, with nothing blocking it when it turns
- [ ] **Second deck on standoffs:** lower deck for the ESP32, drivers, buck converter, switch and fuse; **upper deck for the compartment and the battery**
- [ ] Upper deck fits the compartment, battery holder, keypad and LCD together
- [ ] Battery cells are easy to remove for charging
- [ ] Plate doesn't bend with the battery plus a 500 g item

---

## Wiring

**Power**

```
Battery + → fuse (F5AL250V) → main switch ─┬→ e-stop (KCD1) ─┬→ L298N front (12V input)
                                           │                 ├→ L298N rear (12V input)
                                           │                 └→ one 470–2200 µF capacitor across + and − near the drivers
                                           └→ MP1584EN buck (5.0 V) ─┬→ ESP32 (VIN pin)
                                                                     ├→ both servos (100–1000 µF capacitor at each)
                                                                     └→ sensors, LCD
All grounds joined at one point (battery −, both drivers, buck, ESP32, sensors).
```

- The **e-stop cuts only the motors**; the ESP32 stays on so it can report the fault. Add a sense wire from the motor side of the e-stop to **GPIO 15** through a voltage divider (high = released).
- Do **not** power the ESP32 from the L298N's 5 V output. Use the buck converter. Leave the L298N 5 V terminal unconnected.
- Do **not** power the motors or the robot from the breadboard power module (AMS1117). Bench use only.
- **No battery-measurement divider** (cut Dec 6).
- **E-stop sense:** motor side of the e-stop → 10 kΩ → **GPIO 15** → 4.7 kΩ → GND.
- Use screw terminals and short, fixed wires, not loose jumpers. Loose wires cause fake faults during testing (as the battery jack did on Dec 5).

**Signal pins (robot board: Jaafer's ESP32 DevKit V1)**

Never use GPIO 1, 3 (USB serial) or 6–11 (flash; not broken out). GPIO 0 isn't broken out. Boot-sensitive pins: **12** must stay low at boot, **2** must stay low while uploading, **5, 14, 15** toggle at boot.

Motor names: **A** = front-right, **B** = front-left, **C** = rear-right, **D** = rear-left. The front L298N drives A and B; the rear L298N drives C and D.

|Part|Connect to|
|---|---|
|Front driver: motor A (front-right) IN3/IN4, motor B (front-left) IN1/IN2|GPIO 27, 26 / 12, 13|
|Rear driver: motor C (rear-right) IN1/IN2, motor D (rear-left) IN3/IN4|GPIO 2, 4 / 16, 17|
|ENA / ENB (both drivers)|Jumpers ON, no wires|
|IR sensors left, centre, right|GPIO 34, 39, 36|
|HC-SR04 TRIG / ECHO|GPIO 33 / 35|
|Ultrasonic servo|GPIO 32|
|I²C SDA / SCL (LCD, expanders)|GPIO 21 / 22|
|Latch servo (compartment lock)|GPIO 23|
|E-stop sense|GPIO 15|
|Free|GPIO 5, 14 (toggle at boot), 18, 19, 25|

- **Don't solder wires directly onto the ESP32's pins.** Use Dupont connectors or a female-header socket so the board can be unplugged.
- Connect **all grounds together** (ESP32, both L298Ns, buck, battery −).
- Follow this pin table. If a pin can't be used, **ask Mohammed before choosing another one**: some pins break booting, USB or Wi-Fi readings.
- **HC-SR04 ECHO needs a voltage divider** (1 kΩ + 2 kΩ) before GPIO 35. The ESP32 is damaged by 5 V.
- Power the IR sensors from **3.3 V**, not 5 V.
- If a wheel spins the wrong way, tell Mohammed. It's fixed in code, so don't rewire it.

---

## Compartment (in progress)

- Box with a lid that fits the **upper deck** next to the battery. Size it around the test item.
- **Lock:** SG90 servo latch (with a 100–1000 µF capacitor across its power wires). **Door sensor:** reed switch + magnet. **Item sensor:** IR proximity module inside the box.
- Leave a hole for the wires and space for the keypad and LCD on the outside (Talal's parts, now with you).

---

## Parts to order

Most parts are in hand. Check what is still missing against this list:

|Part|Exact name|Qty|Why|
|---|---|---|---|
|**Fuse holder**|Inline 5×20 mm (M205) fuse holder (F5AL250V fuses owned)|1|Short-circuit protection|
|**Buck converter**|MP1584EN DC-DC step-down module (3 A, adjustable)|1 (+1 spare)|5 V rail for the ESP32, servos and sensors. Don't run both servos at once (about a 2 A continuous limit). Set it to 5.0 V before connecting anything|
|**Emergency stop switch**|KCD1 rocker switch, 6 A, labeled "STOP"|1 (+1 if your main switch is unmarked)|Latching hardware cut of motor power only (FR-37, NFR-08)|
|**Driver capacitor**|Electrolytic capacitor, 470–2200 µF, ≥16 V (e.g., 1000 µF 25 V)|2|Bulk capacitor at the drivers, plus a spare|
|**Servo capacitor**|Electrolytic capacitor, 100–1000 µF, ≥10 V (e.g., 470 µF 16 V)|3|One across each servo (latch and ultrasonic), plus a spare|
|**Spare cells** (optional)|ALZAK 18650 1300 mAh 5C|1–2|Only if cell 1 fails its 24 h check|

No longer needed: the extra IR sensors (spares already), the battery-sense resistors, the BMS board.

Check with Mohammed before ordering anything not on this list.

## Handovers

|You need|
|---|
|Parts (motors, drivers, wheels, ESP32): received. Talal's keypad/LCD/expander parts: received Dec 6|

|You give|To|
|---|---|
|Working robot|Mohammed (done)|
|Second layer and printed compartment|Team|
|Photos, BOM, test results, report text|Talal (report) and Mohammed|

**Files:** put STL files, photos and the BOM in the repo under `Hardware/`. If Git is a problem, send them to Mohammed.

**BOM corrections:** board "ESP32 DevKit V1" (not S3), "TT motor", cells "ALZAK 18650 1300 mAh 5C", buck "MP1584EN", IR "KY-033 ×3" (plus spares), fuse "F5AL250V in an inline 5×20 mm holder", charger "XTAR MC2 Plus", and add the KCD1 switches, capacitors, perfboard, screw terminals and standoffs. Remove the BMS and battery-sense resistors.

---

## Not your job

Firmware, the website, choosing or changing pins, changing the track layout. If something forces a change to any of these, tell Mohammed first.

---

## Instructions for your AI assistant

> You are helping Jaafer with the hardware of a student delivery robot (ESP32 DevKit V1 — classic ESP32, ESP-WROOM-32, 30-pin, not an S3; 4 TT motors with mecanum wheels; 2 L298N drivers with ENA/ENB jumpers on; 3 KY-033 TCRT5000 IR modules on GPIO 34, 39, 36, 20.1 mm apart, 17 mm above the floor; HC-SR04 on an SG90 servo (faces forward while driving; the sidestep was cut); SG90 servo latch; 2S Li-ion 18650 pack (2× ALZAK 1300 mAh cells, no protection board and no battery measurement, so cells are checked by hand with a multimeter and charged individually in an XTAR MC2 Plus); MP1584EN 5 V buck converter; KCD1 rocker switches as main switch and e-stop; F5AL250V fuse in an inline 5×20 mm holder). His scope is the printed chassis and second layer, wiring, power, 3D-printed parts (ultrasonic servo mount, battery mount, compartment), ordering hardware parts, and documenting the hardware. Deadlines: presentation and report both Dec 10; final tests Dec 9. Keep answers practical and step by step; he is comfortable with PCBs and 3D printing but less with programming and Git. Do not change the pin assignments, the track layout or the dates in this brief. If a suggestion would change any of them, say so clearly and tell him to check with Mohammed first. Do not write firmware or website code for him; that belongs to his teammates. Treat the attached Requirement Documentation as the project scope: do not add features that are not in it, and treat its Optional Features as out of scope. Where it conflicts with this brief, follow this brief. When Jaafer is stuck or unsure what to do next, find where he is in the task table and the "Priority actions" list, give him the next single step, and tell him how to check that it worked (using the "Tests" table where one applies) before moving on.
