# Talal: Web & Communication Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** You build everything between the staff and the robot: the website on the laptop, the Wi-Fi link to the robot, and the compartment's keypad and screen code. You work on your own **bench ESP32**, so you never wait for the real robot. You also coordinate the report.

_Updated Dec 6, 2026._

---

## Read this together with the Requirement Documentation

Give your AI **both files**: this brief and the `Requirement Documentation`.

- The requirements document says **what** the system must do. This brief says **which part is yours and how**.
- Where the two differ, **this brief wins**: it contains newer decisions.
- Everything under "Optional Features" in the requirements document is **out of scope** unless Mohammed approves it.

**Decisions made after the requirements document**

- Robot board: **ESP32 DevKit V1** (classic ESP32, ESP-WROOM-32, 30-pin). **Not** an ESP32-S3.
- Your bench board: **ESP32-S3 N16R8** (replaced the NodeMCU-32S on Dec 3). Your keypad/LCD code is tested on it through the PCF8574 and the level shifter; moving it to the robot only needs pin changes.
- Lock: **SG90 servo latch** (no solenoid, no 12 V boost converter)
- LCD: **16×2** with I²C backpack
- Item sensor: **IR proximity module** (proposed)
- Keypad, door sensor, item sensor and buzzer go through **PCF8574 I²C expanders** (the ESP32 has almost no free pins)
- **Obstacles: stop and wait only.** The sidestep was cut on Dec 6, and the VL53L0X sensors are dropped.
- **No battery measurement** (cut Dec 6): the robot sends `"battery": null`, and the status page should show "n/a".
- Still open: what happens if the door closes with no item (UC-04), and the minimum item size (NFR-13)

**Deadlines:** presentation and report both on **Dec 10** (report by midnight). The results in the presentation must match the report.

---

## Your tasks

|#|Task|Done when|Status|
|---|---|---|---|
|1|Agree the **message format** and the **class shape** with Mohammed.|Both implemented|Format implemented in `Website/` (see below)|
|2|Website: login, room selection, dispatch button, status page. Test it against the **fake robot** (`Website/tools/fake_robot.php`).|Full dispatch → status flow works with the fake robot|Built; confirm the full flow|
|3|On your bench ESP32: Wi-Fi access point + comm code (`CommLink`: connect, messages, heartbeat, lost-connection detection). Compartment code (`Compartment`: keypad + LCD + PIN check + servo unlock).|Laptop ↔ bench ESP32 works; correct PIN opens the servo|Keypad/LCD tested on the ESP32-S3; parts handed to Jaafer (Dec 6). Confirm `CommLink`|
|4|Admin page: stop, resume, cancel, compartment override, alerts, event log. Help Mohammed merge your classes (Dec 8). **Slides in Canva.**|Admin controls work on the real robot||
|5|Slide polish, rehearsal.|Ready to present on Dec 10||
|6|**Report coordinator:** you own the Overleaf project and give Mohammed and Jaafer access. Write the Introduction (inputs/outputs), web and communication sections, simulation screenshots; collect the others' sections.|Report submitted by Dec 10 midnight|In progress|

---

## Requirements you own

|Requirement|Your part|
|---|---|
|FR-01–04, NFR-07|Login, roles, lockout, sender accounts, receiver rooms and PINs (UC-01, UC-02)|
|FR-05|Delivery queue page (UC-03)|
|FR-06, FR-07, FR-12, FR-30|Website side of dispatch, unlock, cancel and retrieval (UC-04, UC-05, UC-10)|
|FR-13, FR-32, FR-33|Admin cancel, stop/resume, unlock override (UC-12)|
|FR-31, FR-34, FR-35|Status page, alerts, event log (UC-11, UC-13, UC-14). Battery level is cut|
|FR-24, FR-25, FR-36|`Compartment` class: PIN entry, attempts, LCD prompts (UC-08 keypad/LCD part)|
|FR-38|`CommLink` heartbeat: link lost after **5 s**|
|NFR-06|Keypad/LCD respond < 500 ms; website status refreshes ≤ 2 s|
|NFR-14, NFR-15|2 simultaneous clients; event log keeps 100 events across a reboot (store it on the laptop); a first-time sender dispatches in < 60 s|

The robot decides **when** things happen (timers, state machine). Your website shows it and sends commands; your `Compartment` class reports PIN results.

---

## How it fits together

```
Browser (sender/admin) ──► PHP website + MySQL (laptop, XAMPP)
                                   │  HTTP + JSON
bridge.php (always running) ───────┤
                                   ▼
                     ESP32 access point + HTTP server (robot)
                     Comm task (core 0) ↔ robot tasks (core 1)
```

- The ESP32 creates the Wi-Fi network; the laptop joins it. No internet is needed.
- **The robot is the server; the laptop polls it.** This fits PHP, which works request by request.

### Stack: use what your course covers

|Part|Use|
|---|---|
|Pages|**HTML + CSS**|
|Logic|**PHP** (XAMPP: Apache + PHP + MySQL)|
|Data|**MySQL**: users, receivers/PINs, queue, alerts, event log (event log survives a reboot → NFR-14)|
|Talking to the robot|PHP **cURL** to the ESP32's HTTP endpoints (`ROBOT_URL` in `config.php`: `http://192.168.4.1` for the robot, `http://localhost:8080` for the fake robot)|
|Live status (≤ 2 s, NFR-06)|Status page reloads itself: `<meta http-equiv="refresh" content="2">`. **No JavaScript needed.**|
|Heartbeat (FR-38)|**`bridge.php`**, a small PHP script run from the terminal (`php bridge.php`) that loops every 1 s: gets `/status` from the robot and saves status, alerts and events into MySQL|

- Commands (dispatch, stop, unlock…) are sent **directly** from the PHP page to the robot, so they take effect in under 1 s.
- `bridge.php` must stay running during a demo. If it stops, the robot sees no requests for 5 s and returns to its station, which is the correct safety behaviour.
- A second device (e.g. a phone for the sender) joins the robot's Wi-Fi and opens `http://<laptop IP>/`. Allow Apache through the Windows firewall.

---

## Message format (as implemented in `Website/`)

HTTP + JSON. The ESP32 serves two endpoints. `Website/tools/fake_robot.php` answers exactly like the robot must.

**`POST /cmd`** (laptop → robot), body is one of:

```json
{"type": "dispatch", "room": "B", "pin": "4821"}
{"type": "stop"}  {"type": "resume"}  {"type": "cancel"}
{"type": "unlock"}            // sender loading / admin override
```

Reply: `{"ok": true}` or `{"ok": false, "error": "BUSY"}`

**`GET /status`** (polled every 1 s by `bridge.php`; this is the heartbeat). Reply:

```json
{"state": "DELIVERING", "room": "B", "lastJunction": 1,
 "battery": null, "locked": true, "item": true, "obstacle": false,   // FR-31; battery not measured
 "alerts": [{"code": "WRONG_PIN", "detail": "3 attempts"}],
 "events": ["Arrived at room B"]}
```

- `state` is one of `IDLE`, `DELIVERING`, `ARRIVED`, `RETURNING`, `FAULT`. `bridge.php` sets `OFFLINE` when the robot doesn't answer.
- `alerts` and `events` contain only what is **new since the last poll**; the laptop stores them.
- **Link lost** = the robot receives no request for **5 s** (FR-38, NFR-05).
- `battery` is always `null` (battery measurement cut). Check that the status page shows "n/a" instead of an empty value or 0.

---

## Class shape

Your ESP32 code must drop into Mohammed's firmware, so keep it in classes with **no `setup()`/`loop()` inside them** and **no long `delay()` calls**. The ESP32 side is Arduino C++. (The rest of the robot firmware is procedural; your two classes are the exception, which is fine.)

```cpp
class CommLink {
public:
  void begin();                         // start access point + HTTP server
  void update();                        // call often; handles requests
  bool getCommand(Command &cmd);        // next command from POST /cmd
  void setStatus(const RobotStatus &s); // served on GET /status
  void pushAlert(const char *code, const char *detail);
  void pushEvent(const char *msg);
  bool isConnected();                   // false after 5 s without a request
};

class Compartment {
public:
  void begin();
  void update();                        // read keypad, refresh LCD
  void lock();  void unlock();          // servo
  void setExpectedPin(const char *pin);
  bool pinAccepted();                   // true once after a correct PIN
  int  wrongAttempts();
  void showMessage(const char *line1, const char *line2);
};
```

**Pins must be parameters, not hard-coded.** Your bench board and the robot use different pins:

| |Your bench (ESP32-S3 N16R8)|Robot (ESP32 DevKit V1)|
|---|---|---|
|I²C SDA / SCL|the pins you wired|21 / 22|
|Latch servo|the pin you wired|23|
|PCF8574 addresses|—|0x20 keypad, 0x21 door / item / buzzer|

Pass them in `begin()` or read them from one `config.h`, so moving to the robot means changing three numbers. Write down your bench pins for the report.

**Rules so your classes merge cleanly into the robot firmware:**

- **Don't call `Wire.begin()` inside your classes.** The robot firmware starts the I²C bus once and passes it in, e.g. `compartment.begin(Wire, servoPin)`. On your bench, call `Wire.begin(...)` in your test `main.cpp`.
- **The I²C bus is shared by several FreeRTOS tasks.** Every I²C access in your classes (LCD, keypad) must be wrapped in the shared mutex: take it in `begin()` as a `SemaphoreHandle_t i2cMutex` and use `xSemaphoreTake(i2cMutex, portMAX_DELAY)` / `xSemaphoreGive(i2cMutex)` around each LCD or keypad call.
- **PWM:** the robot's classic ESP32 has 16 LEDC channels; the motors use 8, the ultrasonic servo one, and your latch servo one. Don't use PWM anywhere else.
- **Libraries must work on the classic ESP32** (PlatformIO board `esp32doit-devkit-v1`, Arduino-ESP32 core 3.x), not only on your ESP32-S3. List them with exact versions under `lib_deps` in `platformio.ini`; Mohammed copies the same list into the robot project.
- **Buzzer on the PCF8574:** the expander can sink ~25 mA but source only ~0.1 mA, so the buzzer + goes to 5 V and − to the expander pin (LOW = on).

---

## Bench hardware

Your bench parts (LCD, keypad, PCF8574, level shifter, servo) went to Jaafer on Dec 6 for the compartment. Before merging:

- Write down which expander pin each keypad row and column uses, and the LCD address (0x27 or 0x3F). Jaafer needs them for the wiring.
- The LCD's I²C board is 5 V and pulls SDA/SCL up to 5 V: on the robot it stays behind the level shifter.

---

## Handovers

|You give|To|
|---|---|
|`CommLink` and `Compartment` classes|Mohammed (merge on Dec 8)|
|Working website + admin page|Team|
|Slides|Team|
|The report (you coordinate; Overleaf)|Submitted by Dec 10|

**Files:** website in `Website/`, ESP32 classes in `Firmware/lib/` (or as agreed). Commit often.

---

## Not your job

Motor control, line following, the delivery state machine, FreeRTOS task design. If your code needs something from those, ask Mohammed rather than changing them.

---

## Instructions for your AI assistant

> You are helping Talal build the web interface and communication for a student delivery robot, and coordinate the team's report. The robot is an ESP32 DevKit V1 (classic ESP32, not an S3) running FreeRTOS that creates its own Wi-Fi access point; a PHP + MySQL website (XAMPP) on a laptop joins it and talks to it over HTTP + JSON: the ESP32 serves POST /cmd and GET /status, and a PHP script (bridge.php) polls /status every second as the heartbeat. The format is already implemented in the Website folder (config.php, bridge.php, tools/fake_robot.php); the robot sends "battery": null because battery measurement was cut. Talal knows HTML, CSS, PHP and SQL but not JavaScript, so build the website with those and avoid JavaScript unless it is truly needed; if it is, keep it minimal and explain it line by line. Talal also writes the compartment code (4×4 keypad via PCF8574, I²C LCD 1602, SG90 servo, PIN check); his bench board is an ESP32-S3 N16R8 while the robot uses I²C 21/22 and latch servo 23, so take pins as parameters. All ESP32 code must be classes that another developer drops into existing FreeRTOS firmware: no setup()/loop() inside the classes, no long blocking delays, libraries that work on the classic ESP32. Follow the message format and class shape in this brief exactly. If a change to the format, the class interfaces or the pins seems necessary, say so clearly and tell him to agree it with Mohammed first. Do not write motor, line-following or state-machine code. Deadlines: presentation and report both Dec 10. Treat the attached Requirement Documentation as the project scope: do not add features that are not in it, and treat its Optional Features as out of scope (the obstacle sidestep and battery measurement are cut). Where it conflicts with this brief, follow this brief. When Talal is stuck or unsure what to do next, find where he is in the task table, give him the next single step, and tell him how to check that it worked before moving on.
