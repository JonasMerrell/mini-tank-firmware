// 2S pack monitor: filtered voltage, warn / cutoff state with trip delay.
#pragma once
#include <Arduino.h>

// NoSense: no divider fitted, voltage unknown.
enum class BattState : uint8_t { NoSense, NoPack, Ok, Warn, Cutoff };

class Battery {
 public:
  void begin();
  void update(uint32_t now);  // call ~every 10 ms
  float volts() const { return v_; }
  float rawAdcVolts() const { return adc_; }
  int percent() const;
  BattState state() const { return state_; }
  const char *stateName() const;
  bool driveAllowed() const { return state_ != BattState::Cutoff; }
  // Measured with a multimeter: adjust batt_scale so the reading matches.
  bool calibrate(float measured);

 private:
  float readPack();
  float v_ = 0, adc_ = 0;
  bool primed_ = false;
  BattState state_ = BattState::Ok;
  uint32_t lastSample_ = 0, belowWarnSince_ = 0, belowCutSince_ = 0;
};

extern Battery g_batt;
