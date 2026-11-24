# Jaafer: Hardware Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** You build the physical robot: chassis, wiring, power, 3D-printed parts. Mohammed and Talal program it.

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

|#|Task|Done when|
|---|---|---|
|1|Finish the printed chassis (الهيكل) and pass the checklist below. Order the parts in "Parts to order".|Checklist passed; parts ordered|
|2|Mount the motors and mecanum wheels. Wire the power and the motors. Print and fit the hanging IR sensor bracket and the ultrasonic mount. Tell Mohamed if there are missing parts needed|Robot powers on; each wheel spins when tested|
|3|**Hand the robot to Mohammed**. Measure the top deck first (you need it for the compartment).|Handover done|
|4|Design and print the compartment box. Prepare the servo latch, door sensor and item sensor.|box printed|
|5|Joint session with Mohammed: mount the compartment and its sensors on the robot.|Compartment fixed on the robot|
|6|Joint testing sessions with Mohammed: run the tests and record the results. Take photos. Write the BOM.|Results table filled in|
|7|**Report:** Hardware, power and mechanical sections, plus the BOM.|Text sent to Mohammed or written in Overleaf|

---

## Requirements you own

|Requirement|Your part|
|---|---|
|NFR-01, NFR-02|Physical prototype|
|NFR-08, FR-37|E-stop **cuts motor power in hardware** (wiring)|
|NFR-11|Battery pack and the battery-measurement divider|
|NFR-12|Robot carries at least 500 g (مو مهم)|
|FR-10, NFR-13|Item sensor mounted so it reliably sees the item|
|FR-23|Buzzer mounted where the receiver can hear it|
|NFR-09, NFR-10|Running and recording the reliability and stopping tests (with Mohammed)|

---

## Chassis checklist (printed chassis)

- [ ] **Mecanum rollers form an X when viewed from above** (front-left matches rear-right). If not, swap the wheels before anything else.
- [ ] **Low-speed test:** drive the wheels slowly (Mohammed gives a test sketch). If they stutter or stall at low speed, the wheels are too big for TT motors → switch to **60 mm** mecanum wheels.
- [ ] Rollers don't touch each other or the plate's cut-outs while spinning
- [ ] **IR bracket hangs down** at the front so the sensors sit **3–10 mm** above the floor, height adjustable
- [ ] Ultrasonic sensor faces forward with nothing blocking it
- [ ] **Second deck on standoffs:** lower deck for battery, ESP32, buck converter, switch and fuse; upper deck for the compartment
- [ ] Battery is easy to remove for charging
- [ ] Plate doesn't bend with the battery plus a 500 g item

---

## Wiring

**Power**

```
2S battery → main switch → fuse ─┬→ E-stop (latching) ─┬→ L298N A (12V input)
                                 │                    ├→ L298N B (12V input)
                                 │                    └→ one 470–1000 µF capacitor across + and − near the drivers
                                 └→ 5V buck converter → ESP32 (5V pin) and sensors
All grounds connected together (battery, drivers, buck, ESP32, sensors).
```

- The **e-stop cuts only the motors**; the ESP32 stays on so it can report the fault. Add a sense wire from the motor side of the e-stop to **GPIO 40** through a voltage divider (high = released). The e-stop can come later (Phase 4), but leave room for it in the wiring.
- Do **not** power the ESP32 from the L298N's 5 V output. Use the buck converter.
- **Battery measurement:** battery + → 10 kΩ → **GPIO 1** → 4.7 kΩ → GND. (8.4 V full charge gives about 2.7 V at the pin; safe.)
- **E-stop sense:** motor side of the e-stop → 10 kΩ → **GPIO 40** → 4.7 kΩ → GND.
- Use screw terminals and short, fixed wires, not loose jumpers. Loose wires cause fake faults during testing.

**Signal pins (robot board: Jaafer's ESP32-S3 DevKit)**

Never use GPIO 0, 3, 45, 46 (boot pins), 19, 20 (USB), 35–37 (PSRAM), 38 or 48 (RGB LED). Spare pins: 2, 41, 42.

|Part|Connect to|
|---|---|
|Driver A (left side): front-left motor IN1/IN2, rear-left IN3/IN4|GPIO 4, 5 / 6, 7|
|Driver B (right side): front-right IN1/IN2, rear-right IN3/IN4|GPIO 15, 16 / 17, 18|
|IR sensors S1 (left) → S5 (right)|GPIO 10, 11, 12, 13, 14|
|HC-SR04 TRIG / ECHO|GPIO 21 / 47|
|I²C SDA / SCL (LCD, expanders, VL53L0X)|GPIO 8 / 9|
|Servo (compartment lock)|GPIO 39|

- **Don't solder wires directly onto the ESP32's pins.** Use Dupont connectors or a female-header socket so the board can be unplugged.
- Connect **all grounds together** (ESP32, both L298Ns, battery −).
- Follow this pin table. If a pin can't be used, **ask Mohammed before choosing another one**: some pins break booting, USB or Wi-Fi readings.
- **Before wiring GPIO 39, 40 and 47:** confirm they exist on your board's headers and tell Mohammed.
- Keep the **ENA/ENB jumpers ON** on both L298N boards.
- **HC-SR04 ECHO needs a voltage divider** (1 kΩ + 2 kΩ) before GPIO 47. The ESP32 is damaged by 5 V.
- Power the IR sensors from **3.3 V**, not 5 V.
- If the IR sensors are **5 separate modules** (not one 5-channel board): mount them in one printed bar, evenly spaced about **15 mm** apart, and set each one's sensitivity knob the same way on the tape.
- If a wheel spins the wrong way, tell Mohammed. It's fixed in code, so don't rewire it.

---

## Compartment (Nov 24–30)

- Box with a lid that fits the **upper deck**. Size it around the test item.
- **Lock:** SG90 servo latch. **Door sensor:** reed switch + magnet. **Item sensor:** IR proximity module inside the box.
- Leave a hole for the wires and space for the keypad and LCD on the outside (Talal's part).

---

## Parts to order

|Part|Qty|Needed for|
|---|---|---|
|2S Li-ion 18650 pack with protection board + 2S charger|1 + 1|Power (now)|
|Buck converter, 5 V output, ≥ 3 A|1|Power (now)|
|Main switch, inline fuse + holder, XT60 connectors|1, 1, 2|Power (now)|
|470–1000 µF electrolytic capacitor, ≥ 16 V|2|Power (now)|
|M3 standoffs, screws and nuts|1 set|Second deck|
|PCF8574 I/O Expansion Board Module (with A0–A2 jumpers)|3|Keypad, door/item/buzzer (Talal needs one now)|
|4-Channel I2C Logic Level Converter, bi-directional (BSS138)|2|LCD on the I²C bus|
|Reed switch + magnet, IR proximity module|1 each|Compartment|
|Latching e-stop button (rated for motor current)|1|Safety (later)|
|2× VL53L0X|2|Sidestepping (later)|

Check with Mohammed before ordering anything not on this list.

## Handovers

|You need|
|---|
|Parts (motors, drivers, wheels, ESP32)|

|You give|To|
|---|---|
|Working robot|Mohammed|
|printed compartment|Team|
|Photos, BOM, report text|Mohammed|

**Files:** put STL files, photos and the BOM in the repo under `hardware/`. If Git is a problem, send them to Mohammed.

---

## Not your job

Firmware, the website, choosing or changing pins, changing the track layout. If something forces a change to any of these, tell Mohammed first.

---

## Instructions for your AI assistant

> You are helping Jaafer with the hardware of a student delivery robot (ESP32-S3 DevKit, 4 TT motors with mecanum wheels, 2 L298N drivers, 5-channel IR line sensor, HC-SR04, 2S Li-ion battery, 5 V buck converter). His scope is the printed chassis, wiring, power, 3D-printed parts, ordering hardware parts, and documenting the hardware. Keep answers practical and step by step; he is comfortable with PCBs and 3D printing but less with programming and Git. Do not change the pin assignments, the track layout or the dates in this brief. If a suggestion would change any of them, say so clearly and tell him to check with Mohammed first. Do not write firmware or website code for him; that belongs to his teammates. Treat the attached Requirement Documentation as the project scope: do not add features that are not in it, and treat its Optional Features as out of scope. Where it conflicts with this brief, follow this brief. When Jaafer is stuck or unsure what to do next, find where he is in the task table, give him the next single step, and tell him how to check that it worked before moving on.