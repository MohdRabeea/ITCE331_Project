# Arduino test sketches

Single-file sketches used to test each part on the floor before it was moved into the PlatformIO firmware (`../src` and `../lib`). They are kept as a record of how the robot was developed and are not updated. The PlatformIO project is the real firmware.

| Sketch | What it tested |
|---|---|
| `Step1_Motion` | Step 1: line following alone, with differential (turning) drift correction |
| `Step1_Strafe_Test` | Step 1: drift correction by sliding sideways with the mecanum wheels |
| `Step4_Turn_Test` | Junction crossings, turns and room stops, with the route table in the same file |
| `Final sketch` | The complete single-file robot program that `lib/Motion` and `lib/Delivery` were split from |

Each sketch has its own header with setup steps and what to expect.

**Before flashing a Step 1 sketch:** both Step 1 sketches use the old rear-motor pins, `RR = {2, 4}` and `RL = {16, 17}`. The rear motor wires were later found to be reversed (Dec 9), and the current firmware uses `RR = {4, 2}` and `RL = {17, 16}`. On the current robot, the rear wheels would run backwards unless you swap those pins.

To open a sketch in the Arduino IDE:

1. Install the "esp32 by Espressif Systems" board package.
2. Select **DOIT ESP32 DEVKIT V1**.
3. Open the sketch. The folder and `.ino` names must match: `Final sketch/Final.ino` doesn't, so the IDE offers to move it into a `Final` folder.
