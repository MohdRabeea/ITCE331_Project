# Autonomous Indoor Delivery Robot

A student project for the ITCE331 course. A small mecanum-wheel robot carries an item from a base station to one of three rooms along a taped line. At the room, the receiver unlocks the compartment by typing a PIN on the robot's keypad. Staff dispatch deliveries from a website on a laptop, which talks to the robot over the robot's own Wi-Fi access point.

The prototype runs on an ESP32 with FreeRTOS. The demo route has a station, two junctions and a corner:

- **Room A:** turn right at junction 1.
- **Room B:** turn left at junction 2.
- **Room C:** follow the right-hand corner at the end of the corridor.

## Repository layout

| Path | Contents |
|---|---|
| `firmware/` | PlatformIO project for the robot (ESP32 DevKit V1, Arduino framework, FreeRTOS) |
| `firmware/src/main.cpp` | `setup()`: creates the queues, semaphore and tasks |
| `firmware/lib/` | One module per subsystem (see below) |
| `firmware/Arduino Sketches/` | Single-file test sketches used during development (see its README) |
| `firmware/diagram.json`, `wokwi.toml` | Wokwi simulation of the motors, IR sensors and ultrasonic sensor |
| `Website/` | PHP + MySQL website for senders and the administrator |
| `Hardware/Wiring.xlsx` | Pin map, compartment PCB header, power wiring and bill of materials |
| `Hardware/3D_CAD file/` | Fusion 360 model of the chassis |
| `docs/` | System overview, use case and state machine diagrams, ESP32 pinout |

## Firmware

### Tasks

| Task | Core | Priority | Type | Job |
|---|---|---|---|---|
| Safety | 1 | 4 | Periodic, 50 ms | HC-SR04 reading → obstacle flag + `stopSemaphore` |
| Stop | 1 | 4 | Waits on `stopSemaphore` | Stops the motors the moment an obstacle appears |
| Motion | 1 | 3 | Periodic, 10 ms | Line following, junction actions, stop hold |
| Delivery | 1 | 2 | Waits on its queues | Route table, delivery state machine, keypad / LCD / buzzer |
| Comm | 0 | 1 | Web requests | Website API, test page, log |

Motion reports line events (branch, mark, line lost) to Delivery through `motionEventQueue`. Delivery looks up the route table and answers with a command (straight, turn, stop) through `motionCmdQueue`, so Motion never knows the route. Timeouts are tick-count deadlines; task notifications and software timers are not used.

### Modules (`firmware/lib/`)

| Module | Job |
|---|---|
| `Motors` | Motor pins, per-motor speed compensation, `drive()` and `driveMecanum()` |
| `LineSensor` | Reads the three IR sensors as a 3-bit pattern (left, centre, right) |
| `Events` | Line events that Motion sends to Delivery |
| `Safety` | HC-SR04 obstacle detection |
| `Motion` | Line following (mecanum strafe correction), crossings, turns, manual drive |
| `Delivery` | Route table, delivery state machine, compartment flow |
| `Compartment`, `Buzzer` | Keypad (PCF8574) and 16×2 LCD on I²C, latch servo, buzzer |
| `Comm` | Wi-Fi access point and web server |
| `RobotLog` | Log to Serial and to a buffer the website can read |

### Pins (ESP32 DevKit V1)

| Function | GPIO |
|---|---|
| Motor A, front-right (forward, reverse) | 27, 26 |
| Motor B, front-left | 12, 13 |
| Motor C, rear-right | 4, 2 |
| Motor D, rear-left | 17, 16 |
| IR sensors (left, centre, right) | 34, 39, 36 |
| HC-SR04 TRIG, ECHO | 33, 35 |
| I²C SDA, SCL (keypad expander, LCD) | 21, 22 |
| Latch servo | 32 |
| Buzzer | 25 |

The full wiring, including the compartment PCB and power, is in `Hardware/Wiring.xlsx`. GPIO 12 must stay low at boot and GPIO 2 low while uploading. Both are motor pins, so if flashing fails with the drivers connected, check those two first.

### Build and upload

1. Install [PlatformIO](https://platformio.org/) (VS Code extension or CLI).
2. From `firmware/`, build and upload:

   ```bash
   pio run -t upload
   ```

3. Open the serial monitor at 115200 baud:

   ```bash
   pio device monitor
   ```

The code builds with Arduino-ESP32 core 3.3.x (`platform = espressif32@8.0.0`) and 4.0 (`espressif32@9.0.0`). `platformio.ini` does not pin a version, so a fresh install gets the latest one.

### Using the robot

1. Connect to the Wi-Fi network `Mecanum_Robot` (password `12345678`).
2. Open http://192.168.4.1. The robot's own test page has buttons, a joystick and the live log.

The same command letters also work over Serial:

| Letters | Command |
|---|---|
| `A` `B` `C` | Run to that room |
| `F` | Follow the line only |
| `R` `L` `U` | Turn right, turn left, U-turn |
| `W` | Wheel test |
| `D` | Debug log on/off |
| `X` | Stop |
| `P` `Q` | Pause, resume |
| `K` | Cancel |
| `O` | Unlock |
| `H` | At station |
| `M` | Manual drive |

The web API (`POST /cmd`, `GET /status`, `GET /log`) is described at the top of `firmware/lib/Comm/Comm.h`.

## Website

The website runs on XAMPP (PHP + MySQL) on a laptop connected to the robot's access point.

1. Copy `Website/` into XAMPP's `htdocs` folder.
2. Import `Website/database.sql` into MySQL. It drops and recreates the `delivery_robot` database.
3. Check the robot address in `Website/config.php` and the database login in `Website/db.php`.
4. Start the bridge, which copies the robot's status, events and alerts into the database every second:

   ```bash
   php bridge.php
   ```

5. Open the website and log in.

`database.sql` creates two demo accounts: `admin` / `admin123` and `sender1` / `sender123`. To try the website without the robot, run `Website/tools/fake_robot.php` with PHP's built-in server and point `ROBOT_URL` at it.

## Known limitations

This is a course prototype, not a product:

- **Security:**
  - Passwords and PINs are stored in plain text.
  - The website uses the demo accounts above.
  - The Wi-Fi password is a fixed default.
  - `DEMO_PIN` in `firmware/lib/Delivery/Delivery.cpp` makes every dispatch use the PIN `1234`. Set it to `""` to use each receiver's own PIN from the website.
- **Missing safety hardware:** there is no emergency stop switch, fuse, main switch or battery protection board. Battery voltage is not measured.
- **Delivery flow:**
  - The robot does not drive back to the station; it is carried back and marked "At station".
  - There are no door or item sensors, and no heartbeat check.
  - A blocked path is reported, but the robot then keeps waiting.
- **Simulation:** the Wokwi diagram covers the motors, IR sensors and ultrasonic sensor only. It still has the e-stop switch on GPIO 15, which was dropped from the robot.
