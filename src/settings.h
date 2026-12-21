// Run-time settings, stored in NVS (Preferences namespace "tank").
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

struct DriveServoCfg {
  int16_t center_us;    // pulse at which this servo stands still (trim)
  int16_t deadband_us;  // half-width of its stop band: smallest move starts here
  int16_t span_us;      // centre -> full speed
  bool reverse;         // mirrored mounting
};

struct Settings {
  uint16_t version;
  DriveServoCfg drive[2];  // 0 = left, 1 = right
  float max_speed;  // 0.1..1   overall speed limit
  float expo;       // 0..0.9   stick curve (0 = linear)
  float turn_rate;  // 0.2..1   turn authority in arcade mode
  float accel;      // full-scale per second (ramp); 0 = no ramp
  bool idle_off;    // stop sending pulses when stopped (kills trim creep)
  float batt_scale; // ADC calibration multiplier
  float warn_v;
  float cut_v;
};

constexpr uint16_t SETTINGS_VERSION = 1;

struct WifiCfg {
  String sta_ssid;  // empty = AP only
  String sta_pass;
  String ap_pass;
};

extern Settings g_set;
extern WifiCfg g_wifi;

void settingsDefaults(Settings &s);
void settingsLoad();          // NVS -> g_set, g_wifi (defaults if missing)
void settingsSave();          // g_set -> NVS
void wifiSave();              // g_wifi -> NVS
void settingsSanitize(Settings &s);

// JSON <-> settings. fromJson applies only the keys present (partial update).
void settingsToJson(const Settings &s, JsonObject o);
void settingsFromJson(Settings &s, JsonObjectConst o);
