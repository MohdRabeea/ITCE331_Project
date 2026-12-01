#include <Arduino.h>
#include <Arduino_FreeRTOS.h>
#include <timers.h>

// 74HC595 pins
const uint8_t DATA_PIN  = A0;
const uint8_t LATCH_PIN = A1;
const uint8_t CLOCK_PIN = A2;

// Button pins (active low, internal pull-ups)
const uint8_t BTN_RED   = 5;   // Count up
const uint8_t BTN_GREEN = 4;   // Count down
const uint8_t BTN_BLUE  = 3;   // Reset

// Commands sent with the task notification
const uint32_t CMD_UP    = 1;
const uint32_t CMD_DOWN  = 2;
const uint32_t CMD_RESET = 3;

// Common-anode 7-segment codes for 0-9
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

TaskHandle_t  updateTaskHandle;   // handle of update_count (receiver of the notification)
TimerHandle_t buttonTimer;        // handle of the software timer

// Debounce variables (index 0 = red, 1 = green, 2 = blue)
const uint8_t buttonPins[3] = {BTN_RED, BTN_GREEN, BTN_BLUE};
uint8_t lastReading[3] = {HIGH, HIGH, HIGH};
uint8_t stableState[3] = {HIGH, HIGH, HIGH};

// Display the two-digit number
void displayNumber(uint8_t num) {
  uint8_t tens  = num / 10;   // Left digit
  uint8_t units = num % 10;   // Right digit

  digitalWrite(LATCH_PIN, LOW);
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, DIGITS[units]);
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, DIGITS[tens]);
  digitalWrite(LATCH_PIN, HIGH);
}

// Software timer callback: runs every 20 ms and checks the buttons.
// A callback must never block, so no vTaskDelay() here.
void readButtons(TimerHandle_t xTimer) {
  for (uint8_t i = 0; i < 3; i++) {
    uint8_t reading = digitalRead(buttonPins[i]);

    // Debounce: accept the change only if two readings in a row are the same
    if (reading == lastReading[i] && reading != stableState[i]) {
      stableState[i] = reading;

      if (reading == LOW) {   // button pressed (active low)
        // Send the command (1, 2 or 3) directly to update_count
        xTaskNotify(updateTaskHandle, i + 1, eSetValueWithOverwrite);
      }
    }
    lastReading[i] = reading;
  }
}

// Task: block until a notification arrives, then update the count and display
void update_count(void *pvParameters) {
  (void) pvParameters;
  uint8_t count = 0;
  uint32_t cmd;

  displayNumber(count); // Display the initial number 00

  for (;;) {
    // Wait for the notification and read its value
    xTaskNotifyWait(0x00, 0xFFFFFFFF, &cmd, portMAX_DELAY);

    switch (cmd) {
      case CMD_UP:    count = (count + 1) % 100;  break; // 99 -> 0
      case CMD_DOWN:  count = (count + 99) % 100; break; // 0 -> 99
      case CMD_RESET: count = 0;                  break;
    }
    displayNumber(count);
  }
}

void setup() {
  pinMode(DATA_PIN, OUTPUT);
  pinMode(LATCH_PIN, OUTPUT);
  pinMode(CLOCK_PIN, OUTPUT);

  pinMode(BTN_RED, INPUT_PULLUP);
  pinMode(BTN_GREEN, INPUT_PULLUP);
  pinMode(BTN_BLUE, INPUT_PULLUP);

  // Create the task first so its handle is valid before the timer runs
  xTaskCreate(update_count, "update_count", 128, NULL, 1, &updateTaskHandle);

  // Auto-reload software timer, period 20 ms
  buttonTimer = xTimerCreate("ButtonTimer", pdMS_TO_TICKS(20), pdTRUE, 0, readButtons);
  if (buttonTimer != NULL) {
    xTimerStart(buttonTimer, 0);
  }
}

void loop() {
  // Empty
}