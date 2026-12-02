#pragma once
#include <Arduino.h>

// ---------- IR ----------
// IR sensors, left -> right. 39 and 36 are input-only, no pull-ups.
// Polled from the Motion task only: no interrupts on 36/39 (they glitch while Wi-Fi is active).
extern const uint8_t IR_PINS[3];

// Level a sensor outputs over the tape. The floor test log (Dec 2) shows our KY-033 modules
// output HIGH over the tape: with LOW, the centred tape read as 101.
extern const int LINE_LEVEL;

// Sets pinMode INPUT on the 3 IR pins. Call once from setup().
void lineSensorBegin();

// Returns bits L C R, e.g. 0b011 = centre + right over the tape.
uint8_t readPattern();
