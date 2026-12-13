#include "LineSensor.h"

// Left, centre, right. 34, 39 and 36 are input-only pins with no pull-ups.
const uint8_t IR_PINS[3] = {34, 39, 36};

// Sets IR sensor pins as input.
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
    p = (p << 1) | digitalRead(IR_PINS[i]);  // 1 = tape (sensors output HIGH over the tape)
  }
  return p;
}
