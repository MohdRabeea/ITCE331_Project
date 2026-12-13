#include "Motors.h"

// Motor pins, per-motor speed compensation and the drive functions (see Motors.h).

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

// ---------- Per-motor compensation (Final sketch) ----------
// RL (rear-left) is mechanically stiff in reverse: harder to turn by hand that way (Dec 9).
// Rotating left needs RL in reverse; a stalled RL turns the rotation into a sideways slide.
// Reverse PWM on RL only is multiplied by this (110 * 1.5 = 165; capped at 255).
// Line following never reverses a wheel, so it only affects turns.
// Tune with the wheel test (wheels lifted): RL reverse should start at once and look as fast as the others.
const float RL_REVERSE_GAIN = 1.5;

// Dec 10 wheel test (wheels lifted): FL and RR spin visibly SLOWER than FR and RL, forward and reverse.
// FL + RR are the motors from one supplier, FR + RL from the other (Dec 9). On a mecanum robot a slow
// FL+RR pair makes it slide LEFT when driving straight (that is the drift STRAIGHT_BIAS = 4 was
// cancelling), and it makes the slide-RIGHT correction weak (slow to recover from 001).
// PWM on FL and RR (both directions) is multiplied by this. Tune with the wheel test, then line-follow runs:
//   wheel test: FL/RR should now look as fast as FR/RL.   Follow: drifts left -> 1.25, drifts right -> 1.05.
// 1.0 = off.
const float SLOW_PAIR_GAIN = 1.35;   // Dec 10: 1.15 too weak (7.8 ohm vs 4.1 ohm motors)

// Lowest PWM sent to a turning wheel. Dec 10: tried 80, but it weakened the line-following
// correction (the slow pair of wheels must drop to 54 for a strong slide), so the robot could not
// get back to the line. 0 = off: the frozen Dec 5 behaviour.
const int MIN_PWM = 0;

// ---------- Motors ----------
// Every motor pin OUTPUT + LOW (GPIO 12 must not float high after boot).
void initMotorPins() {
  const uint8_t pins[8] = {FL.fwd, FL.rev, FR.fwd, FR.rev, RL.fwd, RL.rev, RR.fwd, RR.rev};
  for (int i = 0; i < 8; i++) {
    pinMode(pins[i], OUTPUT);
    digitalWrite(pins[i], LOW);
  }
}

// Forward: IN1 = PWM, IN2 = 0. Reverse: IN1 = 0, IN2 = PWM.
void setMotor(Motor m, int speed) {
  if (m.fwd == FL.fwd || m.fwd == RR.fwd) {     // slow pair, both directions
    speed = (int)(speed * SLOW_PAIR_GAIN);
  }
  if (speed < 0 && m.fwd == RL.fwd) {           // RL in reverse only
    speed = (int)(speed * RL_REVERSE_GAIN);
  }
  if (speed != 0 && abs(speed) < MIN_PWM) {
    speed = (speed > 0) ? MIN_PWM : -MIN_PWM;
  }
  speed = constrain(speed, -255, 255); // bounds the input in case we have a bad value like 300 or −400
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
  setMotor(FL, left);   // per-motor gains are applied inside setMotor()
  setMotor(RL, left);
  setMotor(FR, right);
  setMotor(RR, right);
}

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
