#pragma once
#include <Arduino.h>

extern const uint8_t IR_PINS[3];

// Sets IR sensor pins as input.
void lineSensorBegin();

// Returns bits L C R, e.g. 0b011 = centre + right over the tape.
uint8_t readPattern();
