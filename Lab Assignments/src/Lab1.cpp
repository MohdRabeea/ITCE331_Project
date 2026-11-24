
#include <Arduino.h>

const uint8_t DATA_PIN = A0;
const uint8_t LATCH_PIN = A1;
const uint8_t CLOCK_PIN = A2;

const uint8_t BTN_RED = 5;    // Count Up
const uint8_t BTN_GREEN = 4;  // Count Down
const uint8_t BTN_BLUE = 3;   // Reset

const uint8_t DIGITS[10] = {
  0b11000000, // 0
  0b11111001, // 1
  0b10100100, // 2
  0b10110000, // 3
  0b10011001, // 4
  0b10010010, // 5
  0b10000010, // 6
  0b11111000, // 7
  0b10000000, // 8
  0b10010000  // 9
};

uint8_t number = 0;

// Display the two-digit number
void displayNumber(uint8_t num) { 
  uint8_t tens = num / 10; // Extract left digit
  uint8_t units = num % 10; // Extract right digit

  digitalWrite(LATCH_PIN, LOW);

  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, DIGITS[units]);
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, DIGITS[tens]);

  digitalWrite(LATCH_PIN, HIGH);
}

// Button debouncing function
bool buttonPressed(int pin) {
  if (digitalRead(pin) == LOW) { // Push buttons are active low
    delay(50); // Delay to ignore bouncing

    if (digitalRead(pin) == LOW) {
      while (digitalRead(pin) == LOW); // Wait until push button is released
      delay(50); // Delay to ignore bouncing once push button just finished getting pressed

      return true;
    }
  }

  return false;
}

void setup() {
  pinMode(DATA_PIN, OUTPUT);
  pinMode(LATCH_PIN, OUTPUT);
  pinMode(CLOCK_PIN, OUTPUT);

  pinMode(BTN_RED, INPUT_PULLUP);
  pinMode(BTN_GREEN, INPUT_PULLUP);
  pinMode(BTN_BLUE, INPUT_PULLUP);

  displayNumber(number); // Display the initial number 00
}

void loop() {
  // Red button: Count up
  if (buttonPressed(BTN_RED)) {
    number = (number + 1) % 100;
    displayNumber(number);
  }

  // Green button: Count down
  if (buttonPressed(BTN_GREEN)) {
    number = (number + 99) % 100; 
    displayNumber(number);
  }

  // Blue button: Reset
  if (buttonPressed(BTN_BLUE)) {
    number = 0;
    displayNumber(number);
  }
}
