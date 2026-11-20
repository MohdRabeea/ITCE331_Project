#include <Arduino.h>
#include <Arduino_FreeRTOS.h>
#include <queue.h>

// 74HC595 pins
const int DATA_PIN  = A0;
const int LATCH_PIN = A1;
const int CLOCK_PIN = A2;

// Button pins
const int BTN_RED   = 5;   // count up
const int BTN_GREEN = 4;   // count down
const int BTN_BLUE  = 3;   // reset

// 7-segment codes for 0-9
const byte DIGITS[10] = {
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

QueueHandle_t cmdQueue;

// Show a 2-digit number on the displays
void displayNumber(int num) {
  int tens  = num / 10;
  int units = num % 10;

  digitalWrite(LATCH_PIN, LOW);
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, DIGITS[units]);
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, DIGITS[tens]);
  digitalWrite(LATCH_PIN, HIGH);
}

// Task 1: detect a button press and send a command to the queue
void read_swithces(void *pvParameters) {
  int cmd;

  for (;;) {
    cmd = 0;

    if (digitalRead(BTN_RED) == LOW) {
      vTaskDelay(pdMS_TO_TICKS(50));          // debounce
      if (digitalRead(BTN_RED) == LOW) {
        cmd = 1;
        xQueueSend(cmdQueue, &cmd, 0);
        while (digitalRead(BTN_RED) == LOW) {  // wait for release
          vTaskDelay(pdMS_TO_TICKS(10));
        }
        vTaskDelay(pdMS_TO_TICKS(50));
      }
    }

    if (digitalRead(BTN_GREEN) == LOW) {
      vTaskDelay(pdMS_TO_TICKS(50));
      if (digitalRead(BTN_GREEN) == LOW) {
        cmd = 2;
        xQueueSend(cmdQueue, &cmd, 0);
        while (digitalRead(BTN_GREEN) == LOW) {
          vTaskDelay(pdMS_TO_TICKS(10));
        }
        vTaskDelay(pdMS_TO_TICKS(50));
      }
    }

    if (digitalRead(BTN_BLUE) == LOW) {
      vTaskDelay(pdMS_TO_TICKS(50));
      if (digitalRead(BTN_BLUE) == LOW) {
        cmd = 3;
        xQueueSend(cmdQueue, &cmd, 0);
        while (digitalRead(BTN_BLUE) == LOW) {
          vTaskDelay(pdMS_TO_TICKS(10));
        }
        vTaskDelay(pdMS_TO_TICKS(50));
      }
    }

    vTaskDelay(pdMS_TO_TICKS(10));   // let other tasks run
  }
}

// Task 2: wait for a command and update the display
void update_count(void *pvParameters) {
  int count = 0;
  int cmd;

  displayNumber(count);

  for (;;) {
    if (xQueueReceive(cmdQueue, &cmd, portMAX_DELAY) == pdPASS) {
      if (cmd == 1) {
        count++;
        if (count > 99) count = 0;
      }
      else if (cmd == 2) {
        count--;
        if (count < 0) count = 99;
      }
      else if (cmd == 3) {
        count = 0;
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

  cmdQueue = xQueueCreate(10, sizeof(int));

  xTaskCreate(read_swithces, "read_swithces", 128, NULL, 2, NULL);
  xTaskCreate(update_count, "update_count", 128, NULL, 1, NULL);
}

void loop() {
  // empty, FreeRTOS tasks do the work
}