#include "config.h"
#include "arm.h"
#include "servo_out.h"

namespace arm {

struct Joint {
  const char *name;
  int pin;
  float start, lo, hi;  // degrees
  float maxRate;        // degrees per second at full input
  int8_t dir;
};

// Limits copied from the old CircuitPython firmware; tune on the real arm.
static const Joint JOINTS[JOINT_COUNT] = {
    {"swing", PIN_ARM_SWING, 90, 10, 170, 90, 1},
    {"boom", PIN_ARM_BOOM, 130, 60, 170, 90, 1},
    {"stick", PIN_ARM_STICK, 60, 20, 160, 90, 1},
    {"bucket", PIN_ARM_BUCKET, 80, 10, 170, 120, 1},
};
constexpr int SG90_MIN_US = 500, SG90_MAX_US = 2400;

#if ENABLE_ARM
static ServoOut outs[JOINT_COUNT] = {
    ServoOut(PIN_ARM_SWING, LEDC_CH_ARM0 + 0), ServoOut(PIN_ARM_BOOM, LEDC_CH_ARM0 + 1),
    ServoOut(PIN_ARM_STICK, LEDC_CH_ARM0 + 2), ServoOut(PIN_ARM_BUCKET, LEDC_CH_ARM0 + 3)};
#endif
static float pos[JOINT_COUNT];
static volatile float rate[JOINT_COUNT];
static volatile uint32_t lastCmd = 0;
static uint32_t lastUpdate = 0;

static int usFor(float deg) {
  return SG90_MIN_US + (int)(deg / 180.0f * (SG90_MAX_US - SG90_MIN_US));
}

void begin() {
  for (int i = 0; i < JOINT_COUNT; i++) {
    pos[i] = JOINTS[i].start;
    rate[i] = 0;
#if ENABLE_ARM
    outs[i].begin(usFor(pos[i]));
#endif
  }
  lastUpdate = millis();
}

void rates(const float v[JOINT_COUNT]) {
  for (int i = 0; i < JOINT_COUNT; i++) rate[i] = constrain(v[i], -1.0f, 1.0f);
  lastCmd = millis();
}

void hold() {
  for (int i = 0; i < JOINT_COUNT; i++) rate[i] = 0;
}

void update(uint32_t now, bool allowed) {
  float dt = (now - lastUpdate) / 1000.0f;
  lastUpdate = now;
  if (!enabled) return;
  // Signed: lastCmd can be later than `now`, see drive::update.
  if ((int32_t)(now - lastCmd) > (int32_t)FAILSAFE_MS || !allowed) hold();
  for (int i = 0; i < JOINT_COUNT; i++) {
    const Joint &j = JOINTS[i];
    float p = constrain(pos[i] + rate[i] * j.dir * j.maxRate * dt, j.lo, j.hi);
    if (p != pos[i]) {
      pos[i] = p;
#if ENABLE_ARM
      outs[i].writeUs(usFor(p));
#endif
    }
  }
}

int angle(int joint) { return (int)pos[joint]; }
const char *name(int joint) { return JOINTS[joint].name; }

}  // namespace arm
