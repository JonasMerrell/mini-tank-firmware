// Track drive: mixing, expo, speed limit, ramp, failsafe, test mode.
// Inputs may come from any task (WebSocket callbacks, serial); update() runs
// in the main loop and is the only thing that touches the motor outputs.
#pragma once
#include <Arduino.h>

namespace drive {

void begin();  // motors braked, then the driver is enabled by update()

// x = turn (right +), y = forward (+), both -1..1. Refreshes the failsafe.
void arcade(float x, float y);
// l, r = track commands -1..1 (forward +). Refreshes the failsafe.
void tank(float l, float r);
// Keep-alive without changing the command (still refreshes the failsafe).
void keepAlive();
// Immediate stop (disconnect, low battery...). Also ends test mode.
void stop();

// Run one track (0 = L, 1 = R) at v (-1..1, after reverse) for ms.
void test(int ch, float v, uint32_t ms);

// packV = filtered pack voltage, used to keep the motors at or below MOTOR_MAX_V.
void update(uint32_t now, bool allowed, float packV);

struct Status {
  int pct[2];       // motor output in % of pack voltage, signed
  float out[2];     // track command after ramp, -1..1
  bool failsafe;    // no recent control message
  bool test;
};
Status status();

}  // namespace drive
