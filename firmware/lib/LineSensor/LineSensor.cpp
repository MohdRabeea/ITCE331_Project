#include "LineSensor.h"

// IR sensors, left -> right. 39 and 36 are input-only, no pull-ups.
// Polled from the Motion task only: no interrupts on 36/39 (they glitch while Wi-Fi is active).
const uint8_t IR_PINS[3] = {34, 39, 36};

// Level a sensor outputs over the tape. The floor test log (Dec 2) shows our KY-033 modules
// output HIGH over the tape: with LOW, the centred tape read as 101.
const int LINE_LEVEL = HIGH;

// ---------- Geometry ----------
// Tape 20.3 mm, sensors 20.1 mm apart centre-to-centre, 17 mm above the floor.
//    Spacing is slightly less than the tape, so drifting can briefly read 011/110:
//     events must be confirmed on EVENT_CONFIRM consecutive reads before acting.

void lineSensorBegin() {
  pinMode(IR_PINS[0], INPUT);
  pinMode(IR_PINS[1], INPUT);
  pinMode(IR_PINS[2], INPUT);
}

// ---------- IR ----------
// Returns bits L C R, e.g. 0b011 = centre + right over the tape.
uint8_t readPattern() {
  uint8_t p = 0;
  for (int i = 0; i < 3; i++) {
    p = (p << 1) | (digitalRead(IR_PINS[i]) == LINE_LEVEL ? 1 : 0);
  }
  return p;
}
