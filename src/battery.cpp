#include "battery.h"
#include "config.h"
#include "settings.h"

Battery g_batt;

void Battery::begin() {
#if !HAS_BATT_SENSE
  state_ = BattState::NoSense;  // PIN_BATT floats: never read it
  return;
#endif
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BATT, ADC_11db);  // 0..~2.5 V usable on the C3
  pinMode(PIN_BATT, INPUT);
  v_ = readPack();
  primed_ = true;
}

float Battery::readPack() {
  // analogReadMilliVolts uses the factory eFuse calibration.
  uint32_t sum = 0;
  for (int i = 0; i < 8; i++) sum += analogReadMilliVolts(PIN_BATT);
  adc_ = sum / 8.0f / 1000.0f;
  return adc_ * BATT_DIVIDER * g_set.batt_scale;
}

void Battery::update(uint32_t now) {
  if (state_ == BattState::NoSense) return;
  if (now - lastSample_ < 20) return;
  lastSample_ = now;
  float v = readPack();
  // ~1 s time constant at 50 Hz: rides through servo current spikes.
  v_ = primed_ ? v_ + (v - v_) * 0.02f : v;
  primed_ = true;

  if (v_ < BATT_NOPACK_V) {  // USB only (bench): servos are unpowered anyway
    state_ = BattState::NoPack;
    belowWarnSince_ = belowCutSince_ = 0;
    return;
  }
  if (state_ == BattState::NoPack) state_ = BattState::Ok;

  if (v_ < g_set.cut_v) {
    if (!belowCutSince_) belowCutSince_ = now;
  } else {
    belowCutSince_ = 0;
  }
  if (v_ < g_set.warn_v) {
    if (!belowWarnSince_) belowWarnSince_ = now;
  } else {
    belowWarnSince_ = 0;
  }

  if (state_ == BattState::Cutoff) {
    // Latched: a resting Li-ion bounces back a few hundred mV once the load
    // is gone, so only release once it's clearly been charged.
    if (v_ > g_set.cut_v + 0.6f) state_ = BattState::Ok;
    return;
  }
  if (belowCutSince_ && now - belowCutSince_ > BATT_TRIP_MS) {
    state_ = BattState::Cutoff;
  } else if (belowWarnSince_ && now - belowWarnSince_ > BATT_TRIP_MS) {
    state_ = BattState::Warn;
  } else if (!belowWarnSince_ && v_ > g_set.warn_v + 0.1f) {
    state_ = BattState::Ok;
  }
}

int Battery::percent() const {
  if (state_ == BattState::NoPack || state_ == BattState::NoSense) return -1;
  // Rough resting Li-ion curve, per cell.
  static const float cell[] = {3.30f, 3.50f, 3.60f, 3.70f, 3.75f, 3.80f,
                               3.85f, 3.92f, 4.00f, 4.08f, 4.20f};
  float c = v_ / 2.0f;
  if (c <= cell[0]) return 0;
  for (int i = 1; i < 11; i++) {
    if (c < cell[i]) return (int)((i - 1 + (c - cell[i - 1]) / (cell[i] - cell[i - 1])) * 10);
  }
  return 100;
}

const char *Battery::stateName() const {
  switch (state_) {
    case BattState::NoSense: return "nosense";
    case BattState::NoPack: return "nopack";
    case BattState::Ok: return "ok";
    case BattState::Warn: return "warn";
    case BattState::Cutoff: return "cutoff";
  }
  return "?";
}

bool Battery::calibrate(float measured) {
  if (state_ == BattState::NoSense) return false;
  float raw = adc_ * BATT_DIVIDER;
  if (raw < BATT_NOPACK_V || measured < 4.0f || measured > 9.0f) return false;
  float scale = measured / raw;
  if (scale < 0.8f || scale > 1.2f) return false;
  g_set.batt_scale = scale;
  v_ = measured;
  return true;
}
