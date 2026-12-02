#include "Motors.h"

// ---------- Pins ----------
// Motors: {IN forward, IN reverse}.
// {fwd, rev, trim}. Tune trim on the final power setup: drive straight on the floor for ~2 m,
// curves left -> raise FL/RL trim, curves right -> raise FR/RR trim.
const Motor FR = {27, 26, 0};   // A: front-right
const Motor FL = {12, 13, 0};  // B: front-left (slower than the others)
const Motor RR = {2, 4, 0};     // C: rear-right
const Motor RL = {16, 17, 0};   // D: rear-left

// ---------- Motors ----------
// ENA/ENB jumpers ON, PWM on the IN pins (Arduino-ESP32 analogWrite, 8 LEDC channels).
// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
void setMotor(Motor m, int speed) {
  if (speed > 0) speed += m.trim;        // boost in the direction of motion
  else if (speed < 0) speed -= m.trim;   // 0 stays 0: a stop is always a full stop
  speed = constrain(speed, -255, 255); // bounds the input incase we have a bad value like 300 or −400
  if (speed >= 0) {
    analogWrite(m.rev, 0);
    analogWrite(m.fwd, speed);
  } else {
    analogWrite(m.fwd, 0);
    analogWrite(m.rev, -speed);
  }
}

// Last values sent to drive(), kept for the debug print.
int cmdLeft = 0;
int cmdRight = 0;

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right) {
  cmdLeft = left;
  cmdRight = right;
  setMotor(FL, left);   // FL's extra speed now comes from its trim in setMotor()
  setMotor(RL, left);
  setMotor(FR, right);
  setMotor(RR, right);
}
