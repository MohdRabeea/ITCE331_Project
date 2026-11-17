# Talal: Web & Communication Brief

**Project:** Autonomous Indoor Delivery Robot (ITCE331) **Your role:** You build everything between the staff and the robot: the website on the laptop, the Wi-Fi link to the robot, and the compartment's keypad and screen code. You work on the **spare ESP32**, so you never wait for the real robot.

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
|1|Agree the **message format** and the **class shape** with Mohammed (drafts below).|Both written in `docs/`|
|2|Website skeleton: login, room selection, dispatch button, status page. Test it against a **fake robot** script that answers like the real one.|Full dispatch → status flow works with the fake robot|
|3|On the spare ESP32: Wi-Fi access point + comm code (connect, messages, heartbeat, lost-connection detection). Then the compartment code: keypad + LCD + PIN check + servo unlock.|Laptop ↔ spare ESP32 works; correct PIN opens the servo|
|4|Admin page: stop, resume, cancel, compartment override, alerts, event log. Help Mohammed merge your classes. **Slides in Canva.**|Admin controls work on the real robot|
|5|Slide polish, rehearsal.|Ready to present|
|6|**Report:** Introduction (inputs/outputs), web and communication sections, simulation screenshots.|Written in Overleaf|

---

## Requirements you own

|Requirement|Your part|
|---|---|
|FR-01–04, NFR-07|Login, roles, lockout, sender accounts, receiver rooms and PINs (UC-01, UC-02)|
|FR-05|Delivery queue page (UC-03)|
|FR-06, FR-07, FR-12, FR-30|Website side of dispatch, unlock, cancel and retrieval (UC-04, UC-05, UC-10)|
|FR-13, FR-32, FR-33|Admin cancel, stop/resume, unlock override (UC-12)|
|FR-31, FR-34, FR-35|Status page, alerts, event log (UC-11, UC-13, UC-14)|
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

### Stack: use what your course (ITCS330) covers

|Part|Use|
|---|---|
|Pages|**HTML + CSS**|
|Logic|**PHP** (XAMPP: Apache + PHP + MySQL)|
|Data|**MySQL**: users, receivers/PINs, queue, alerts, event log (event log survives a reboot → NFR-14)|
|Talking to the robot|PHP **cURL** to the ESP32's HTTP endpoints|
|Live status (≤ 2 s, NFR-06)|Status page reloads itself: `<meta http-equiv="refresh" content="2">`. **No JavaScript needed.**|
|Heartbeat (FR-38)|**`bridge.php`**, a small PHP script run from the terminal (`php bridge.php`) that loops every 1 s: gets `/status` from the robot and saves status, alerts and events into MySQL|

- Commands (dispatch, stop, unlock…) are sent **directly** from the PHP page to the robot, so they take effect in under 1 s.
- `bridge.php` must stay running during a demo. If it stops, the robot sees no requests for 5 s and returns to its station, which is the correct safety behaviour.
- A second device (e.g. a phone for the sender) joins the robot's Wi-Fi and opens `http://<laptop IP>/`. Allow Apache through the Windows firewall.

---

## Draft message format (finalize Thursday)

HTTP + JSON. The ESP32 serves two endpoints. Field names are a proposal.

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
 "battery": 78, "locked": true, "item": true, "obstacle": false,   // FR-31
 "alerts": [{"code": "WRONG_PIN", "detail": "3 attempts"}],
 "events": ["Arrived at room B"]}
```

- `alerts` and `events` contain only what is **new since the last poll**; the laptop stores them.
- **Link lost** = the robot receives no request for **5 s** (FR-38, NFR-05).

---

## Draft class shape (finalize Thursday)

Your ESP32 code must drop into Mohammed's firmware, so keep it in classes with **no `setup()`/`loop()` inside them** and **no long `delay()` calls**. The ESP32 side is Arduino C++.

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

Test each class with your own small `main.cpp` on the spare ESP32.

---

## Hardware for your bench

| Part                             | Connection                                     | From                   |
| -------------------------------- | ---------------------------------------------- | ---------------------- |
| Spare ESP32 + USB **data** cable | —                                              | Mohammed or Jaafer     |
| LCD 1602 with I²C backpack       | SDA 21, SCL 22, address 0x27 (or 0x3F)         | Mohammed (starter kit) |
| 4×4 keypad                       | Through the PCF8574                            | Mohammed (starter kit) |
| PCF8574 I²C expander             | SDA 21, SCL 22, address 0x20                   | To buy (Jaafer orders) |
| I²C level shifter                | Between the ESP32 and the LCD                  | To buy (Jaafer orders) |
| SG90 servo                       | Signal on GPIO 4                               | Mohammed (starter kit) |
| Breadboard power module          | Powers the servo; connect all grounds together | Mohammed (starter kit) |
| Breadboard + jumper wires        | —                                              | Mohammed (starter kit) |

- The LCD's I²C board is 5 V and pulls SDA/SCL up to 5 V. **Use the level shifter or remove its pull-up resistors** before connecting it to the ESP32.
- Run an I²C scanner first to confirm the addresses.
- Until the PCF8574 and level shifter arrive: build and test the `Compartment` class in **Wokwi** (it has a keypad, an I²C LCD 1602 and a servo). On real hardware, wire the keypad to spare pins **for testing only**, behind the same class, so swapping to the PCF8574 later is easy.

---

## Handovers

**You need:** the final message format and class shape, agreed with Mohammed.

|You give|To|
|---|---|
|`CommLink` and `Compartment` classes|Mohammed|
|Working website + admin page|Team|
|Slides|Team|

**Files:** website in `web/`, ESP32 classes in `firmware/lib/` (or as agreed). Commit often.

---

## Not your job

Motor control, line following, the delivery state machine, FreeRTOS task design. If your code needs something from those, ask Mohammed rather than changing them.

---

## Instructions for your AI assistant

> You are helping Talal build the web interface and communication for a student delivery robot. The robot is an ESP32 running FreeRTOS that creates its own Wi-Fi access point; a PHP + MySQL website (XAMPP) on a laptop joins it and talks to it over HTTP + JSON: the ESP32 serves POST /cmd and GET /status, and a PHP script (bridge.php) polls /status every second as the heartbeat. Talal knows HTML, CSS, PHP and SQL but not JavaScript, so build the website with those and avoid JavaScript unless it is truly needed; if it is, keep it minimal and explain it line by line. Talal also writes the compartment code (4×4 keypad via PCF8574, I²C LCD 1602, SG90 servo, PIN check) on a spare ESP32. All ESP32 code must be classes that another developer drops into existing FreeRTOS firmware: no setup()/loop() inside the classes, no long blocking delays. Follow the message format and class shape in this brief exactly. If a change to the format, the class interfaces or the pins seems necessary, say so clearly and tell him to agree it with Mohammed first. Do not write motor, line-following or state-machine code. Treat the attached Requirement Documentation as the project scope: do not add features that are not in it, and treat its Optional Features as out of scope. Where it conflicts with this brief, follow this brief. When Talal is stuck or unsure what to do next, find where he is in the task table, give him the next single step, and tell him how to check that it worked before moving on.