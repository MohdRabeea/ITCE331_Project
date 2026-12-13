#include "Compartment.h"

// Compartment: keypad (PCF8574) + 16x2 LCD on the shared I2C bus, and the latch servo (LEDC).

#ifndef COMP_SERVO_RES_BITS
#define COMP_SERVO_RES_BITS 14        // ESP32-S3 LEDC max is 14 bits (also defined in Compartment.h)
#endif

namespace {
struct Lock {                       // takes the shared I2C mutex for the length of one call
  SemaphoreHandle_t m;
  explicit Lock(SemaphoreHandle_t mm) : m(mm) { if (m) xSemaphoreTake(m, portMAX_DELAY); }
  ~Lock() { if (m) xSemaphoreGive(m); }
};
const char KEYS[4][4] = {{'D','C','B','A'}, {'#','9','6','3'}, {'0','8','5','2'}, {'*','7','4','1'}};
const uint8_t LCD_RS = 0x01, LCD_EN = 0x04, LCD_BL = 0x08;   // standard PCF8574 LCD backpack
}

// ---------------- setup ----------------
void Compartment::begin(TwoWire &wire, SemaphoreHandle_t i2cMutex, int servoPin) {
  _wire = &wire;
  _mutex = i2cMutex;
  _servoPin = servoPin;

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  // Robot: report a failed attach (e.g. the channel's timer already used at another frequency)
  if (!ledcAttachChannel(_servoPin, 50, COMP_SERVO_RES_BITS, COMP_SERVO_CHANNEL)) {
    Serial.printf("Compartment: servo LEDC attach FAILED (pin %d, channel %d)\r\n", _servoPin, COMP_SERVO_CHANNEL);
  }
#else
  ledcSetup(COMP_SERVO_CHANNEL, 50, COMP_SERVO_RES_BITS);
  ledcAttachPin(_servoPin, COMP_SERVO_CHANNEL);
#endif
  lock();                                          // always start locked (NFR-08)

#ifdef COMP_KEYPAD_GPIO
  const int rows[4] = COMP_ROW_PINS, cols[4] = COMP_COL_PINS;
  for (int i = 0; i < 4; i++) { pinMode(rows[i], OUTPUT); digitalWrite(rows[i], HIGH); pinMode(cols[i], INPUT_PULLUP); }
#else
  { Lock l(_mutex); wr(COMP_KEYPAD_ADDR, 0xFF); }  // all lines released
#endif
  // Robot: find the LCD backpack (COMP_LCD_ADDR first, then the two usual addresses)
  {
    Lock l(_mutex);
    const uint8_t tryAddr[3] = {(uint8_t)COMP_LCD_ADDR, 0x27, 0x3F};
    _lcdAddr = 0;
    for (int i = 0; i < 3 && !_lcdAddr; i++) {
      _wire->beginTransmission(tryAddr[i]);
      if (_wire->endTransmission() == 0) _lcdAddr = tryAddr[i];
    }
  }
  if (!_lcdAddr) { Serial.print("Compartment: no LCD found at 0x27 / 0x3F\r\n"); _lcdAddr = COMP_LCD_ADDR; }
  lcdInit();                                       // ~60 ms of waits, once, at startup only
  showMessage("Compartment", "Starting...");
}

// ---------------- servo ----------------
void Compartment::servoWriteUs(int us) {
  const uint32_t maxDuty = (1UL << COMP_SERVO_RES_BITS) - 1;
  uint32_t duty = (uint32_t)us * maxDuty / 20000UL;   // 20 ms period at 50 Hz
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(_servoPin, duty);
#else
  ledcWrite(COMP_SERVO_CHANNEL, duty);
#endif
}
void Compartment::lock()   { servoWriteUs(COMP_SERVO_LOCKED_US); }
void Compartment::unlock() { servoWriteUs(COMP_SERVO_UNLOCKED_US); }

// ---------------- public state API (called from other tasks) ----------------
void Compartment::setExpectedPin(const char *pin) {
  portENTER_CRITICAL(&_mux);
  _len = 0; _entry[0] = '\0';
  _accepted = false; _pinOk = false; _override = false;
  _wrong = 0; _wrongAt = 0; _armedAt = millis();
  if (pin && strlen(pin) == 4) { strlcpy(_expected, pin, sizeof(_expected)); _armed = true; }
  else { _expected[0] = '\0'; _armed = false; }
  portEXIT_CRITICAL(&_mux);
}
bool Compartment::hashPressed() {               // Robot
  portENTER_CRITICAL(&_mux);
  bool h = _hash; _hash = false;
  portEXIT_CRITICAL(&_mux);
  return h;
}
bool Compartment::pinAccepted() {
  portENTER_CRITICAL(&_mux);
  bool a = _accepted; _accepted = false;
  portEXIT_CRITICAL(&_mux);
  return a;
}
int Compartment::wrongAttempts() { return _wrong; }
void Compartment::showMessage(const char *l1, const char *l2) {
  portENTER_CRITICAL(&_mux);
  strlcpy(_msg1, l1 ? l1 : "", sizeof(_msg1));
  strlcpy(_msg2, l2 ? l2 : "", sizeof(_msg2));
  _override = true; _pinOk = false;
  portEXIT_CRITICAL(&_mux);
}

// ---------------- keypad ----------------
char Compartment::readKeypad() {
#ifdef COMP_KEYPAD_GPIO
  const int rows[4] = COMP_ROW_PINS, cols[4] = COMP_COL_PINS;
  char key = 0;
  for (int r = 0; r < 4 && !key; r++) {
    digitalWrite(rows[r], LOW);
    for (int c = 0; c < 4; c++) if (digitalRead(cols[c]) == LOW) { key = KEYS[r][c]; break; }
    digitalWrite(rows[r], HIGH);
  }
  return key;
#else
  // PCF8574: P0-P3 = rows (driven low one at a time), P4-P7 = columns (read)
  char key = 0;
  Lock l(_mutex);
  for (int r = 0; r < 4 && !key; r++) {
    wr(COMP_KEYPAD_ADDR, 0xF0 | (0x0F & ~(1 << r)));
    _wire->requestFrom((uint8_t)COMP_KEYPAD_ADDR, (uint8_t)1);
    if (!_wire->available()) continue;
    uint8_t cols = (_wire->read() >> 4) & 0x0F;
    for (int c = 0; c < 4; c++) if (!(cols & (1 << c))) { key = KEYS[r][c]; break; }
  }
  wr(COMP_KEYPAD_ADDR, 0xFF);
  return key;
#endif
}

char Compartment::scanKey(uint32_t now) {       // debounce: same key on two scans 20 ms apart, once per press
  if (now - _lastScan < 20) return 0;
  _lastScan = now;
  char k = readKeypad(), out = 0;
  if (k && k == _lastKey && !_keyHandled) { out = k; _keyHandled = true; }
  if (!k) _keyHandled = false;
  _lastKey = k;
  return out;
}

void Compartment::handleKey(char key, uint32_t now) {
  portENTER_CRITICAL(&_mux);
  if (key == '#') _hash = true;                  // Robot: collection confirm
  if (_armed) {
    if (key >= '0' && key <= '9') {
      if (_len < 4) { _entry[_len++] = key; _entry[_len] = '\0'; }
      if (_len == 4) {                           // 4 digits = submit
        if (strcmp(_entry, _expected) == 0) { _accepted = true; _pinOk = true; _armed = false; }
        else { _wrong++; _wrongAt = now; if (_wrong >= COMP_MAX_ATTEMPTS) _armed = false; }
        _len = 0; _entry[0] = '\0';
      }
    } else if (key == '*') { _len = 0; _entry[0] = '\0'; }   // * = clear
  }
  portEXIT_CRITICAL(&_mux);
}

// ---------------- LCD (HD44780 behind a PCF8574 backpack, no library) ----------------
void Compartment::wr(uint8_t addr, uint8_t v) { _wire->beginTransmission(addr); _wire->write(v); _wire->endTransmission(); }
void Compartment::lcdSend4(uint8_t nib, bool rs) {
  uint8_t d = (nib << 4) | LCD_BL | (rs ? LCD_RS : 0);
  wr(_lcdAddr, d | LCD_EN);
  wr(_lcdAddr, d & ~LCD_EN);
}
void Compartment::lcdSend(uint8_t v, bool rs) { lcdSend4(v >> 4, rs); lcdSend4(v & 0x0F, rs); }
void Compartment::lcdInit() {
  Lock l(_mutex);
  delay(50);
  lcdSend4(0x03, false); delay(5);
  lcdSend4(0x03, false); delay(1);
  lcdSend4(0x03, false); delay(1);
  lcdSend4(0x02, false);                         // 4-bit mode
  lcdSend(0x28, false);                          // 2 lines, 5x8 font
  lcdSend(0x0C, false);                          // display on, no cursor
  lcdSend(0x06, false);                          // entry mode
  lcdSend(0x01, false); delay(2);                // clear
}
void Compartment::lcdWriteLine(int line, const char *t) {
  Lock l(_mutex);
  lcdSend(0x80 | (line ? 0x40 : 0x00), false);
  for (int i = 0; i < 16; i++) lcdSend((uint8_t)t[i], true);
}

void Compartment::refreshLcd(uint32_t now) {
  char l1[17], l2[17];
  bool show = true;
  portENTER_CRITICAL(&_mux);
  if (_override) { snprintf(l1, 17, "%-16.16s", _msg1); snprintf(l2, 17, "%-16.16s", _msg2); }
  else if (_pinOk) { snprintf(l1, 17, "%-16s", "PIN accepted"); snprintf(l2, 17, "%-16s", "Unlocking..."); }
  else if (!_armed && _wrong >= COMP_MAX_ATTEMPTS) { snprintf(l1, 17, "%-16s", "Wrong PIN"); snprintf(l2, 17, "%-16s", "No tries left"); }
  else if (_armed) {
    int left = COMP_MAX_ATTEMPTS - _wrong;
    if (_wrongAt && now - _wrongAt < 1500) { snprintf(l1, 17, "%-16s", "Wrong PIN"); snprintf(l2, 17, "Tries left: %-4d", left); }
    else {
      char stars[5] = "";
      for (int i = 0; i < _len; i++) stars[i] = '*';
      stars[_len] = '\0';
      int secs = COMP_RESPONSE_SECONDS - (int)((now - _armedAt) / 1000);
      if (secs < 0) secs = 0;
      snprintf(l1, 17, "%-16s", "Enter PIN");
      snprintf(l2, 17, "%-4s Left:%d %3ds", stars, left, secs);
    }
  } else show = false;                           // nothing of ours to show: leave the screen alone
  portEXIT_CRITICAL(&_mux);
  if (!show) return;
  if (strcmp(l1, _shown1)) { lcdWriteLine(0, l1); strlcpy(_shown1, l1, 17); }
  if (strcmp(l2, _shown2)) { lcdWriteLine(1, l2); strlcpy(_shown2, l2, 17); }
}

void Compartment::update() {
  uint32_t now = millis();
  char k = scanKey(now);
  if (k) handleKey(k, now);
  refreshLcd(now);
}
