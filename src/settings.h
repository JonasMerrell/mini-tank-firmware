// Run-time settings, stored in NVS (Preferences namespace "tank").
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

struct DriveMotorCfg {
  uint8_t min_pct;    // smallest output that still turns the track (0..50 %)
  uint8_t power_pct;  // 50..100 %: turn the faster side down to drive straight
  bool reverse;
};

struct Settings {
  uint16_t version;
  DriveMotorCfg drive[2];  // 0 = left, 1 = right
  float max_speed;  // 0.1..1   overall speed limit
  float expo;       // 0..0.9   stick curve (0 = linear)
  float turn_rate;  // 0.2..1   turn authority in arcade mode
  float accel;      // full-scale per second (ramp); 0 = no ramp
  float batt_scale; // ADC calibration multiplier
  float warn_v;
  float cut_v;
};

constexpr uint16_t SETTINGS_VERSION = 2;

struct WifiCfg {
  String sta_ssid;  // empty = AP only
  String sta_pass;
  String ap_pass;
  String ap_name;   // empty = MiniTank-XXXX (from the MAC)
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
