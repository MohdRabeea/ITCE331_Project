#pragma once
#include <Arduino.h>

// =====================================================================
// Comm (step 4): the robot's Wi-Fi access point and web server, ported from the Final sketch.
// Speaks the same API as Talal's website (Website/config.php + bridge.php), so the website works
// unchanged, and serves the built-in test page (buttons, joystick, live log) at http://192.168.4.1
//
// Wi-Fi access point: SSID "Mecanum_Robot", password "12345678", address 192.168.4.1
//   POST /cmd  {"type":"dispatch","room":"B","pin":"2222"} -> {"ok":true} / {"ok":false,"error":"BUSY"}
//        types: dispatch (pin: receiver's 4 digits, checked on the keypad), stop (pause in place),
//               resume, cancel, unlock (loading at the station, or override while the robot stands still)
//   GET  /status          -> {"state":"DELIVERING","room":"B","lastJunction":1,"battery":null,"locked":true,
//                             "item":true,"obstacle":false,"alerts":[...],"events":[...]} (+ test fields)
//        events and alerts are handed over ONCE (the bridge stores them); ?peek=1 leaves them (test page)
//   GET  /log, /log?since=N -> everything printed (first line of the since-version: "next=M")
//   GET  /cmd?c=A[&pin=1234] -> any command letter (test page), see Delivery.h
//   GET  /drive?f=&s=&t=  -> joystick: forward / slide right / rotate clockwise PWM
//   GET  /reset           -> stop the motors and restart the ESP32
//
// Comm task (aperiodic, core 0 with the Wi-Fi stack): serves web requests. Handlers never touch the
// motors or the run state: they read Delivery's status snapshot and queue commands to Delivery.
// =====================================================================

extern const char *AP_SSID;
extern const char *AP_PASSWORD;

// ---------- Task configuration ----------
extern const UBaseType_t COMM_PRIORITY;  // 1: lowest
extern const BaseType_t COMM_CORE;       // 0: with the Wi-Fi stack, away from the control tasks
extern const uint32_t COMM_STACK;
extern TaskHandle_t commTaskHandle;

// Start the access point and register the web routes. Call in setup() before creating the Comm task.
void commBegin();

// ---------- Task prototype ----------
void commTask(void *param);
