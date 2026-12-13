#pragma once
#include <Arduino.h>

// =====================================================================
// Motors: the four TT motors on two L298N drivers (ENA/ENB jumpers ON, PWM on the IN pins).
// drive() = left/right sides, driveMecanum() = forward + sideways + rotation for the mecanum wheels.
// =====================================================================

// ---------- Pins ----------
// Motors: {IN forward, IN reverse}.
struct Motor {
  uint8_t fwd;
  uint8_t rev;
};

extern const Motor FR;  // A: front-right
extern const Motor FL;  // B: front-left
extern const Motor RR;  // C: rear-right
extern const Motor RL;  // D: rear-left

// Sideways direction: +1 normally. Set to -1 if "slide right" moves the robot left.
extern const int STRAFE_DIR;

// ---------- Per-motor compensation (Final sketch, Dec 9-10) ----------
extern const float RL_REVERSE_GAIN;  // RL is stiff in reverse: reverse PWM on RL only is multiplied by this
extern const float SLOW_PAIR_GAIN;   // FL + RR are the slower motor pair: their PWM (both directions) is multiplied by this
extern const int MIN_PWM;            // lowest PWM sent to a turning wheel, 0 = off

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
// Every motor pin OUTPUT + LOW. Call first in setup() (GPIO 12 must not float high after boot).
void initMotorPins();

// speed -255..255: positive = forward, negative = reverse, 0 = stop.
// The gains above are applied here, after the debug values (cmdXX) are recorded.
void setMotor(Motor m, int speed);

// Last values sent to each wheel by drive() / driveMecanum(), kept for the debug print.
// These are the commanded values, BEFORE the gains in setMotor().
extern int cmdFL;
extern int cmdFR;
extern int cmdRL;
extern int cmdRR;

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right);

// Mecanum drive: forward > 0 = ahead, sideways > 0 = slide right, turn > 0 = rotate clockwise (right).
// Wheel types on opposite corners (FL and RR one type, FR and RL the other).
void driveMecanum(int forward, int sideways, int turn);
