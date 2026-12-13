#pragma once
#include <Arduino.h>

// LineSensor: three KY-033 (TCRT5000) IR modules, polled by the Motion task (no interrupts).

// IR sensor pins, left -> right
extern const uint8_t IR_PINS[3];

// Sets IR sensor pins as input.
void lineSensorBegin();

// Returns bits L C R, e.g. 0b011 = centre + right over the tape.
uint8_t readPattern();
