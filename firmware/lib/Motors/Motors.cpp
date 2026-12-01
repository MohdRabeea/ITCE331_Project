#include "Motors.h"

// ---------- Pins ----------
// Motors: {IN forward, IN reverse}.
const Motor FR = {12, 13};  // A: front-right
const Motor FL = {27, 26};  // B: front-left
const Motor RR = {2, 4};    // C: rear-right
const Motor RL = {16, 17};  // D: rear-left

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
void setMotor(Motor m, int speed) {
  speed = constrain(speed, -255, 255); // bounds the input incase we have a bad value like 300 or −400
  if (speed >= 0) {
    analogWrite(m.rev, 0);
    analogWrite(m.fwd, speed);
  } else {
    analogWrite(m.fwd, 0);
    analogWrite(m.rev, -speed);
  }
}

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right) {
  setMotor(FL, left);
  setMotor(RL, left);
  setMotor(FR, right);
  setMotor(RR, right);
}
