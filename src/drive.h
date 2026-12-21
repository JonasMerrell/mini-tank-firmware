// Track drive: mixing, expo, speed limit, ramp, failsafe, trim, test/cal modes.
// Inputs may come from any task (WebSocket callbacks, serial); update() runs
// in the main loop and is the only thing that touches the servo outputs.
#pragma once
#include <Arduino.h>

namespace drive {

void begin();  // outputs the stop pulse on both tracks right away

// x = turn (right +), y = forward (+), both -1..1. Refreshes the failsafe.
void arcade(float x, float y);
// l, r = track commands -1..1 (forward +). Refreshes the failsafe.
void tank(float l, float r);
// Keep-alive without changing the command (still refreshes the failsafe).
void keepAlive();
// Immediate stop (disconnect, low battery...). Also ends test mode.
void stop();

// Trim mode: both servos get exactly their centre pulse while active.
void calMode();
// Run one track (0 = L, 1 = R) at v (-1..1, after trim/reverse) for ms.
void test(int ch, float v, uint32_t ms);

void update(uint32_t now, bool allowed);

struct Status {
  int us[2];        // pulse being output (0 = pulses off)
  float out[2];     // track command after ramp, -1..1
  bool failsafe;    // no recent control message
  bool cal, test;
};
Status status();

}  // namespace drive
