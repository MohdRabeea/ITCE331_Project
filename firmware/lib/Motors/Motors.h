#pragma once
#include <Arduino.h>

// ---------- Pins ----------
// Motors: {IN forward, IN reverse, trim}.
struct Motor {
  uint8_t fwd;
  uint8_t rev;
  int trim;   // extra PWM for a weaker motor, added only while it moves (0 stays 0)
};

extern const Motor FR;  // A: front-right
extern const Motor FL;  // B: front-left
extern const Motor RR;  // C: rear-right
extern const Motor RL;  // D: rear-left

// Sideways direction: +1 normally. Set to -1 if "slide right" moves the robot left.
extern const int STRAFE_DIR;

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
// speed -255..255: positive = forward, negative = reverse, 0 = stop.
void setMotor(Motor m, int speed);

// Last values sent to each wheel by drive() / driveMecanum(), kept for the debug print.
extern int cmdFL;
extern int cmdFR;
extern int cmdRL;
extern int cmdRR;

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right);

// Mecanum drive: forward > 0 = ahead, sideways > 0 = slide right, turn > 0 = rotate clockwise (right).
// Wheel types on opposite corners (FL and RR one type, FR and RL the other).
void driveMecanum(int forward, int sideways, int turn);
