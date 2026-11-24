#include <Arduino.h>
#include <Arduino_FreeRTOS.h>
#include <queue.h>

// 74HC595 pins
const uint8_t DATA_PIN  = A0;
const uint8_t LATCH_PIN = A1;
const uint8_t CLOCK_PIN = A2;

// Button pins (active low, internal pull-ups)
const uint8_t BTN_RED   = 5;   // Count up
const uint8_t BTN_GREEN = 4;   // Count down
const uint8_t BTN_BLUE  = 3;   // Reset

// Queue commands
const uint8_t CMD_UP    = 1;
const uint8_t CMD_DOWN  = 2;
const uint8_t CMD_RESET = 3;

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

// Use at least 1 tick so lower-priority tasks get CPU time.
const TickType_t POLL_TICKS = 1;

QueueHandle_t cmdQueue;

// Display the two-digit number
void displayNumber(uint8_t num) {
  uint8_t tens  = num / 10;   // Left digit
  uint8_t units = num % 10;   // Right digit

  digitalWrite(LATCH_PIN, LOW);
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, DIGITS[units]);
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, DIGITS[tens]);
  digitalWrite(LATCH_PIN, HIGH);
}


// vTaskDelay is used instead of delay() so the CPU is released to other tasks while waiting.
bool buttonPressed(uint8_t pin) {
  if (digitalRead(pin) == LOW) {  // Push buttons are active low
    vTaskDelay(pdMS_TO_TICKS(50)); // Ignore press bounce

    if (digitalRead(pin) == LOW) {
      while (digitalRead(pin) == LOW) {  // Wait until button is released
        vTaskDelay(POLL_TICKS);
      }
      vTaskDelay(pdMS_TO_TICKS(50)); // Ignore release bounce
      return true;
    }
  }
  return false;
}

// Task 1: periodically poll the buttons and send a command on each press
void read_switches(void *pvParameters) {
  (void) pvParameters;
  uint8_t cmd;

  for (;;) {
    if (buttonPressed(BTN_RED)) {
      cmd = CMD_UP;
      xQueueSend(cmdQueue, &cmd, 0);
    }
    if (buttonPressed(BTN_GREEN)) {
      cmd = CMD_DOWN;
      xQueueSend(cmdQueue, &cmd, 0);
    }
    if (buttonPressed(BTN_BLUE)) {
      cmd = CMD_RESET;
      xQueueSend(cmdQueue, &cmd, 0);
    }

    vTaskDelay(POLL_TICKS); // Polling period (1 tick), lets other tasks run
  }
}

// Task 2: block until a command arrives, then update the count and display
void update_count(void *pvParameters) {
  (void) pvParameters;
  uint8_t count = 0;
  uint8_t cmd;

  displayNumber(count); // Display the initial number 00

  for (;;) {
    if (xQueueReceive(cmdQueue, &cmd, portMAX_DELAY) == pdPASS) {
      switch (cmd) {
        case CMD_UP:    count = (count + 1) % 100;  break; // 99 -> 0
        case CMD_DOWN:  count = (count + 99) % 100; break; // 0 -> 99
        case CMD_RESET: count = 0;                  break;
      }
      displayNumber(count);
    }
  }
}

void setup() {
  pinMode(DATA_PIN, OUTPUT);
  pinMode(LATCH_PIN, OUTPUT);
  pinMode(CLOCK_PIN, OUTPUT);

  pinMode(BTN_RED, INPUT_PULLUP);
  pinMode(BTN_GREEN, INPUT_PULLUP);
  pinMode(BTN_BLUE, INPUT_PULLUP);

  cmdQueue = xQueueCreate(10, sizeof(uint8_t));

  if (cmdQueue != NULL) {
    xTaskCreate(read_switches, "read_switches", 192, NULL, 2, NULL);
    xTaskCreate(update_count,  "update_count",  192, NULL, 1, NULL);
  }
  
}

void loop() {
  // Empty
}