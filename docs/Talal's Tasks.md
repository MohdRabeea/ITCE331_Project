# Talal: Web & Communication Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** You built everything between the staff and the robot: the website on the laptop and the compartment's keypad, screen and buzzer code. You also coordinate the report and the slides.

_Updated Dec 12, 2026._

---

## Read this together with the Requirement Documentation

Give your AI **both files**: this brief and the `Requirement Documentation`.

- The requirements document describes the full design. Its "Scope status" table and _Prototype_ notes say what the prototype actually does. This brief says **which part is yours**.
- Where the two differ, **this brief wins**: it contains newer decisions.
- Everything under "Optional Features" in the requirements document is **out of scope**.

**The system as built (Dec 12)**

- Robot board: **ESP32 DevKit V1** (classic ESP32). Your bench board was the ESP32-S3 N16R8.
- Your **compartment PCB** (keypad via PCF8574 0x20, 16×2 I²C LCD via the BSS138 level shifter, latch servo, buzzer) is wired to the robot: I²C **21/22**, latch servo **GPIO 32**, buzzer **GPIO 25** (HIGH = on, not on the expander).
- Your **`Compartment` and `Buzzer` classes** are merged into the robot firmware (`Firmware/lib/`) with small changes: the LCD address (0x27 or 0x3F) is found at boot, `hashPressed()` reports the **#** key, and the servo uses LEDC channel 15 (build flag).
- **The robot-side web link is Mohammed's `Comm` module**, not a `CommLink` class. It serves your API (`POST /cmd`, `GET /status`) unchanged, so your website works as it is. Tested with the website on Dec 10 and on the FreeRTOS firmware on Dec 12.
- **No door sensor and no item sensor.** The robot sets `item` true at dispatch and false on collection.
- At the room: correct PIN → unlocks, LCD "Collect item / Press # when done" → receiver presses **#** (or 2 min) → locked, "Delivery successful". **3 wrong PINs or no PIN in 2 min → alert, item stays locked, robot stays at the room.**
- **No return trip.** The robot is carried back and staff press **"At station"** (command H, on the robot's test page). State **RETURNING is never sent**.
- **No heartbeat** (FR-38 not implemented): if `bridge.php` stops, the robot does **not** return; the website just shows it offline.
- **No emergency stop switch** (dropped Dec 10). The website's Stop button is the way to stop the robot remotely.
- Battery not measured: `"battery": null`.

**Deadline:** report and demo on **Sunday Dec 13**. The results in the presentation must match the report.

---

## Your tasks

|#|Task|Done when|Status|
|---|---|---|---|
|1|Website: login + lockout, users and PINs, queue, dispatch, status, alerts, event log, admin controls|Works with the real robot|Done (robot controlled from the website on Dec 10)|
|2|Compartment PCB and `Compartment` / `Buzzer` classes|Merged and working on the robot|Done (merged by Mohammed Dec 12)|
|3|Explain your website code to Mohammed|He can answer questions on it|Done (PDF explanation)|
|4|**Website fixes before the demo** (see below)|All four checked|To do|
|5|**Report coordinator:** Overleaf, Introduction (inputs/outputs), web and compartment sections, collect the others' sections, submit|Submitted Dec 13|In progress|
|6|Shared slide template; your own slides; rehearsal|Ready for Dec 13|In progress|
|7|Attend Mohammed's firmware walkthrough|You can answer the instructor's questions on the whole system|Dec 12 night|

### Website fixes before the demo

|#|Fix|Why|
|---|---|---|
|1|`status_panel.php`: show **"n/a"** for the battery when it is null (now it shows **0%** and an empty bar)|The robot never measures the battery|
|2|Remove or reword the text about **emergency stop** and **"returns the robot to its station"** (`status.php` note, the RETURNING hint in `status_panel.php`, the comment in `bridge.php`)|Neither exists in the prototype; the report and demo must match|
|3|On the users page, the receivers' rooms must be named exactly **A, B, C**, each with a 4-digit PIN|The robot only accepts rooms A/B/C, and rejects a dispatch without a valid PIN (`BAD_PIN`)|
|4|Decide with Mohammed whether an **"At station"** button is needed on the website|Today it is only on the robot's test page; adding it to the website needs a new command type in the firmware|

---

## Requirements you own

|Requirement|Your part|
|---|---|
|FR-01–04, NFR-07|Login, roles, lockout, sender accounts, receiver rooms and PINs|
|FR-05|Delivery queue page|
|FR-06, FR-07, FR-12, FR-30|Website side of dispatch, unlock, cancel and retrieval|
|FR-13, FR-32, FR-33|Admin cancel, stop/resume, unlock override|
|FR-31, FR-34, FR-35|Status page, alerts, event log|
|FR-24, FR-36|`Compartment` class: PIN entry, attempts, LCD prompts|
|NFR-06, NFR-14, NFR-15|Keypad/LCD < 500 ms; status refresh ≤ 2 s; 2 clients; event log kept in MySQL|

FR-38 (heartbeat), FR-10 (item sensor) and FR-28 (door sensor) are cut.

---

## How it fits together

```
Browser (sender/admin) ──► PHP website + MySQL (laptop, XAMPP)
                                   │  HTTP + JSON (cURL)
bridge.php (polls every 1 s) ──────┤
                                   ▼
          Robot: Wi-Fi access point "Mecanum_Robot" (password 12345678), http://192.168.4.1
          Comm task (core 0) ↔ Delivery task (core 1) ↔ Motion / Safety tasks (core 1)
```

- The robot is the server; the laptop polls it. `ROBOT_URL` in `config.php`: `http://192.168.4.1` (robot) or `http://localhost:8080` (fake robot).
- The robot also serves its own **test page** at `http://192.168.4.1` (buttons, joystick, live log). Mohammed uses it for testing and for "At station".

## Message format (unchanged)

**`POST /cmd`**:

```json
{"type": "dispatch", "room": "B", "pin": "4821"}
{"type": "stop"}  {"type": "resume"}  {"type": "cancel"}  {"type": "unlock"}
```

Reply: `{"ok": true}` or `{"ok": false, "error": "..."}`. Errors: `BUSY` (not idle, or unlock while moving), `BAD_REQUEST` (room not A/B/C), `BAD_PIN` (not 4 digits), `NOT_STOPPED` (resume while not stopped), `UNKNOWN_COMMAND`, `QUEUE_FULL`.

**`GET /status`**:

```json
{"state": "DELIVERING", "room": "B", "lastJunction": 1, "battery": null,
 "locked": true, "item": true, "obstacle": false,
 "alerts": [{"code": "WRONG_PIN", "detail": "3 wrong PIN entries at room B. Item kept locked."}],
 "events": ["Arrived at room B"]}
```

- `state`: `IDLE`, `DELIVERING`, `ARRIVED`, `FAULT` (an administrator stop also shows as FAULT). `RETURNING` is not used. `bridge.php` sets `OFFLINE`.
- Alert codes: `WRONG_PIN`, `NO_RESPONSE`, `PATH_BLOCKED`, `LINE_LOST`, `TURN_FAILED`.
- Events include: Departed for room X, Junction N, Arrived at room X, PIN accepted / Administrator override, Delivery successful, Dispatch cancelled, Delivery cancelled, Stopped / Resumed by administrator, Compartment unlocked / re-locked, Back at station.
- Extra fields (`detail`, `motion`, `pattern`, `distanceCm`…) are for the test page; the website ignores them.

---

## Not your job

Motor control, line following, the delivery state machine, FreeRTOS. If your code needs something from those, ask Mohammed.

---

## Instructions for your AI assistant

> You are helping Talal, who built the website and the compartment code of a student delivery robot and now coordinates the report and slides (due Sunday Dec 13). The robot is an ESP32 DevKit V1 running FreeRTOS that creates its own Wi-Fi access point (Mecanum_Robot, 192.168.4.1); a PHP + MySQL website (XAMPP) on a laptop talks to it over HTTP + JSON: POST /cmd (dispatch with room A/B/C and a 4-digit PIN, stop, resume, cancel, unlock) and GET /status, polled every second by bridge.php. Talal's Compartment and Buzzer classes (PCF8574 keypad at 0x20, 16×2 I²C LCD behind a level shifter, SG90 latch servo on GPIO 32, buzzer on GPIO 25) are merged into Mohammed's firmware; the robot-side web link is Mohammed's procedural Comm module. Not in the prototype, and not to be described as working: return to station (the robot is carried back, then "At station"), heartbeat / link-loss return, emergency stop switch, door and item sensors, battery measurement. Talal knows HTML, CSS, PHP and SQL but not JavaScript, so avoid JavaScript. Do not change the message format or firmware; if a change seems necessary, tell him to agree it with Mohammed. For the report, keep every section consistent with the Requirement Documentation's Scope status table and Prototype notes. Where the Requirement Documentation conflicts with this brief, follow this brief. When Talal is stuck, find where he is in the task table, give him the next single step, and tell him how to check it worked.
