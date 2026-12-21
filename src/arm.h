// Excavator arm (future): 4 SG90 positional servos, rate-controlled.
// Disabled unless ENABLE_ARM is 1 in config.h; nothing touches the arm pins
// otherwise. To bring it up: set ENABLE_ARM 1, check the JOINTS table limits
// in arm.cpp against the real arm, and add the arm controls to the page
// (the WebSocket already accepts {"t":"arm","v":[swing,boom,stick,bucket]}).
#pragma once
#include "config.h"

namespace arm {

constexpr int JOINT_COUNT = 4;
constexpr bool enabled = ENABLE_ARM;

void begin();
// Joint rates -1..1 (fraction of the joint's max speed). Refreshes the
// arm's own failsafe; on timeout the joints hold where they are.
void rates(const float v[JOINT_COUNT]);
void hold();  // stop moving, keep position
void update(uint32_t now, bool allowed);
int angle(int joint);
const char *name(int joint);

}  // namespace arm
