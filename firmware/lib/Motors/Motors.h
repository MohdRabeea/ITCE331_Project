#pragma once
#include <Arduino.h>

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
class Motor {
public:
  // Motors: {IN forward, IN reverse}.
  Motor(uint8_t fwd, uint8_t rev);

  // speed -255..255: positive = forward, negative = reverse, 0 = stop.
  void set(int speed) const;

private:
  uint8_t fwd;
  uint8_t rev;
};

extern const Motor FR;  // A: front-right
extern const Motor FL;  // B: front-left
extern const Motor RR;  // C: rear-right
extern const Motor RL;  // D: rear-left

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right);
