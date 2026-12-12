#pragma once
#include <Arduino.h>
#include <freertos/FreeRTOS.h>

// Talal's Buzzer class (robot_test bench code, Dec 12), unchanged. Robot: GPIO 25 on the PCB.
// Active buzzer, non-blocking. Same rules as the other classes:
// no setup()/loop() inside, no delay(), pin passed in begin().
// Bench: direct GPIO (HIGH = on). Robot: will move to the PCF8574 at 0x21;
// only the inside of write() changes then, not the callers. Agree with Mohammed.

#ifndef BUZZER_PIN
#define BUZZER_PIN 7                  // bench pin on the ESP32-S3
#endif

class Buzzer {
public:
  void begin(int pin, bool activeLow = false);   // activeLow = true if wired + to 3V3, - to the pin
  void on();                                     // continuous (e.g. door left open, FR-28)
  void off();                                    // stops everything, including a pattern
  void beep(uint8_t count, uint16_t onMs, uint16_t offMs);  // pattern; replaces any current one
  void update();                                 // call often (every 10-20 ms) from ONE task
  bool busy();                                   // true while a pattern or on() is active

private:
  int _pin = -1;
  bool _activeLow = false;
  portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;   // beep()/on()/off() may come from another task

  bool _continuous = false;
  uint8_t _left = 0;            // beeps still to play
  uint16_t _onMs = 0, _offMs = 0;
  bool _sounding = false;
  uint32_t _nextAt = 0;
  bool _start = false;          // a new pattern was requested

  void write(bool sound);
};
