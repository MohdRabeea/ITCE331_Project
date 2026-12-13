#include "Buzzer.h"

// Non-blocking beep patterns: beep()/on()/off() only set the pattern, update() drives the pin.

void Buzzer::begin(int pin, bool activeLow) {
  _pin = pin;
  _activeLow = activeLow;
  pinMode(_pin, OUTPUT);
  write(false);                                  // silent at start
}

void Buzzer::write(bool sound) {
  if (_pin < 0) return;
  digitalWrite(_pin, (sound ^ _activeLow) ? HIGH : LOW);   // digital only, no PWM (servo owns it)
}

void Buzzer::on() {
  portENTER_CRITICAL(&_mux);
  _continuous = true; _left = 0; _start = false;
  portEXIT_CRITICAL(&_mux);
}

void Buzzer::off() {
  portENTER_CRITICAL(&_mux);
  _continuous = false; _left = 0; _start = false; _sounding = false;   // silent immediately
  portEXIT_CRITICAL(&_mux);
}

void Buzzer::beep(uint8_t count, uint16_t onMs, uint16_t offMs) {
  portENTER_CRITICAL(&_mux);
  _continuous = false; _sounding = false;
  _left = count; _onMs = onMs; _offMs = offMs;
  _start = count > 0;
  portEXIT_CRITICAL(&_mux);
}

bool Buzzer::busy() {
  portENTER_CRITICAL(&_mux);
  bool b = _continuous || _left > 0 || _start;
  portEXIT_CRITICAL(&_mux);
  return b;
}

void Buzzer::update() {
  uint32_t now = millis();
  bool sound;

  portENTER_CRITICAL(&_mux);
  if (_start) {                                  // new pattern: first beep starts now
    _start = false;
    _sounding = true;
    _nextAt = now + _onMs;
  } else if (_left > 0 && (int32_t)(now - _nextAt) >= 0) {
    if (_sounding) {                             // one beep finished
      _sounding = false;
      _left--;
      _nextAt = now + _offMs;
    } else {                                     // gap finished: next beep
      _sounding = true;
      _nextAt = now + _onMs;
    }
  }
  sound = _continuous || _sounding;
  portEXIT_CRITICAL(&_mux);

  write(sound);
}
