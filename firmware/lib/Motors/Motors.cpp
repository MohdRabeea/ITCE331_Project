#include "Motors.h"

// ---------- Pins ----------
// Motors: {fwd, rev}.
const Motor FR = {27, 26};   // A: front-right {IN3, IN4}
const Motor FL = {12, 13};   // B: front-left {IN1, IN2}
// Rear jumpers follow the wiring table: D2->IN1, D4->IN2, D16->IN3, D17->IN4.
// The rear motor wires are soldered to the OUT pins the opposite way round, so forward is the
// second IN of each pair (W test, Dec 9).
const Motor RR = {4, 2};     // C: rear-right {IN2, IN1}
const Motor RL = {17, 16};   // D: rear-left {IN4, IN3}

// Sideways direction: +1 normally. Set to -1 if "slide right" moves the robot left.
const int STRAFE_DIR = 1;

// ---------- Motors ----------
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

// Last values sent to each wheel by drive() / driveMecanum(), kept for the debug print.
int cmdFL = 0;
int cmdFR = 0;
int cmdRL = 0;
int cmdRR = 0;

// Differential drive: left side (FL, RL) and right side (FR, RR).
void drive(int left, int right) {
  cmdFL = left;
  cmdRL = left;
  cmdFR = right;
  cmdRR = right;
  setMotor(FL, left);   // per-motor trim is applied inside setMotor()
  setMotor(RL, left);
  setMotor(FR, right);
  setMotor(RR, right);
}

// .... CODE BELOW NEEDS REVIEW

// Mecanum drive: forward > 0 = ahead, sideways > 0 = slide right, turn > 0 = rotate clockwise (right).
// Wheel types on opposite corners (FL and RR one type, FR and RL the other):
//   slide right = FL and RR forward, FR and RL backward (STRAFE_DIR = -1 reverses it).
void driveMecanum(int forward, int sideways, int turn) {
  sideways *= STRAFE_DIR;
  int fl = forward + sideways + turn;
  int fr = forward - sideways - turn;
  int rl = forward - sideways + turn;
  int rr = forward + sideways - turn;

  // If any wheel is over 255, scale all four down together so the direction of travel is kept
  // (constrain() in setMotor() would clip only the big ones and bend the path).
  int biggest = max(max(abs(fl), abs(fr)), max(abs(rl), abs(rr)));
  if (biggest > 255) {
    fl = fl * 255 / biggest;
    fr = fr * 255 / biggest;
    rl = rl * 255 / biggest;
    rr = rr * 255 / biggest;
  }

  cmdFL = fl;
  cmdFR = fr;
  cmdRL = rl;
  cmdRR = rr;
  setMotor(FL, fl);
  setMotor(FR, fr);
  setMotor(RL, rl);
  setMotor(RR, rr);
}
