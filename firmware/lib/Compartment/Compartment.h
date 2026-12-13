#pragma once
// Compartment class (from the compartment bench code, Dec 12), merged into the robot firmware.
// Robot changes, marked "Robot:" below: LCD address found at begin() (0x27 or 0x3F), '#' key reported
// with hashPressed() (receiver confirms collection), servo LEDC channel set in platformio.ini.
#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
// ---- One place for everything that changes between bench and robot (override with -D build flags) ----
#ifndef COMP_LCD_ADDR
#define COMP_LCD_ADDR 0x27            // or 0x3F: run an I2C scanner first
#endif
#ifndef COMP_KEYPAD_ADDR
#define COMP_KEYPAD_ADDR 0x20         // PCF8574 for the keypad
#endif
#ifndef COMP_SERVO_CHANNEL
#define COMP_SERVO_CHANNEL 7          // LEDC channel for the servo. Robot: 15 (build flag); motors use 0-7
#endif
#ifndef COMP_SERVO_LOCKED_US
#define COMP_SERVO_LOCKED_US 1000      // pulse width when locked.  TUNE on the real latch
#endif
#ifndef COMP_SERVO_UNLOCKED_US
#define COMP_SERVO_UNLOCKED_US 2000   // pulse width when unlocked. TUNE on the real latch
#endif
#ifndef COMP_MAX_ATTEMPTS
#define COMP_MAX_ATTEMPTS 3           // FR-25
#endif
#ifndef COMP_RESPONSE_SECONDS
#define COMP_RESPONSE_SECONDS 120     // shown on the LCD only; the state machine owns the real timer
#endif
#ifndef COMP_SERVO_RES_BITS
#define COMP_SERVO_RES_BITS 14        // ESP32-S3 LEDC max is 14 bits (the original ESP32 allowed 16+)
#endif
// Test-only: define COMP_KEYPAD_GPIO to read the keypad from spare GPIOs until the PCF8574 arrives
#ifdef COMP_KEYPAD_GPIO
  #ifndef COMP_ROW_PINS
  #define COMP_ROW_PINS {23, 14, 27, 26}
  #endif
  #ifndef COMP_COL_PINS
  #define COMP_COL_PINS {25, 33, 32, 16}
  #endif
#endif

class Compartment {
public:
  // I2C bus is started by the caller (never Wire.begin() in here). Mutex is the shared I2C mutex.
  void begin(TwoWire &wire, SemaphoreHandle_t i2cMutex, int servoPin);
  void update();                                   // call often: scans keypad, refreshes LCD
  void lock();   void unlock();                    // servo latch
  void setExpectedPin(const char *pin);            // non-empty = arm PIN entry. "" or nullptr = disarm
  bool pinAccepted();                              // true once after a correct PIN
  bool hashPressed();                              // Robot: true once after '#' was pressed (any time)
  uint8_t lcdAddress() { return _lcdAddr; }        // Robot: LCD address in use
  int  wrongAttempts();                            // since the last setExpectedPin()
  void showMessage(const char *line1, const char *line2);  // overrides the PIN screen until the next arm

private:
  TwoWire *_wire = nullptr;
  SemaphoreHandle_t _mutex = nullptr;
  int _servoPin = -1;
  portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;   // guards the small state below (no I2C inside)

  char _expected[5] = "";  char _entry[5] = "";  int _len = 0;
  bool _armed = false, _accepted = false, _pinOk = false, _override = false;
  int _wrong = 0;
  bool _hash = false;                              // Robot: '#' pressed, not yet read
  uint8_t _lcdAddr = COMP_LCD_ADDR;                // Robot: found at begin()
  uint32_t _armedAt = 0, _wrongAt = 0;
  char _msg1[17] = "", _msg2[17] = "";
  char _shown1[17] = "", _shown2[17] = "";

  uint32_t _lastScan = 0;
  char _lastKey = 0;
  bool _keyHandled = false;

  char readKeypad();
  char scanKey(uint32_t now);
  void handleKey(char key, uint32_t now);
  void refreshLcd(uint32_t now);
  void servoWriteUs(int us);
  void wr(uint8_t addr, uint8_t value);
  void lcdSend4(uint8_t nib, bool rs);
  void lcdSend(uint8_t v, bool rs);
  void lcdInit();
  void lcdWriteLine(int line, const char *text16);
};
