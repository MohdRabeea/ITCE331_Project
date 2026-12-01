#include "Motors.h"

// ---------- Pins ----------
// Motors: {IN forward, IN reverse}.
const Motor FR = {12, 13};  // A: front-right
const Motor FL = {27, 26};  // B: front-left
const Motor RR = {2, 4};    // C: rear-right
const Motor RL = {16, 17};  // D: rear-left

Motor::Motor(uint8_t fwd, uint8_t rev) : fwd(fwd), rev(rev) {}

// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
void Motor::set(int speed) const {
  speed = constrain(speed, -255, 255); // bounds the input incase we have a bad value like 300 or −400
  if (speed >= 0) {
    analogWrite(rev, 0);
    analogWrite(fwd, speed);
  } else {
    analogWrite(fwd, 0);
    analogWrite(rev, -speed);
  }
}

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right) {
  FL.set(left);
  RL.set(left);
  FR.set(right);
  RR.set(right);
}
