#include "settings.h"
#include <Preferences.h>
#include "config.h"

Settings g_set;
WifiCfg g_wifi;

static Preferences prefs;

void settingsDefaults(Settings &s) {
  s.version = SETTINGS_VERSION;
  for (int i = 0; i < 2; i++) {
    s.drive[i].center_us = 1500;
    s.drive[i].deadband_us = 0;
    s.drive[i].span_us = 500;
  }
  s.drive[0].reverse = false;
  s.drive[1].reverse = true;  // mirrored: right servo runs the other way
  s.max_speed = 0.7f;
  s.expo = 0.3f;
  s.turn_rate = 0.7f;
  s.accel = 4.0f;  // 0 -> full in 250 ms
  s.idle_off = false;
  s.batt_scale = 1.0f;
  s.warn_v = 6.8f;
  s.cut_v = 6.4f;
}

void settingsSanitize(Settings &s) {
  for (auto &d : s.drive) {
    d.center_us = constrain(d.center_us, 1300, 1700);
    d.deadband_us = constrain(d.deadband_us, 0, 150);
    d.span_us = constrain(d.span_us, 100, 900);
  }
  s.max_speed = constrain(s.max_speed, 0.1f, 1.0f);
  s.expo = constrain(s.expo, 0.0f, 0.9f);
  s.turn_rate = constrain(s.turn_rate, 0.2f, 1.0f);
  s.accel = constrain(s.accel, 0.0f, 50.0f);
  s.batt_scale = constrain(s.batt_scale, 0.8f, 1.2f);
  s.cut_v = constrain(s.cut_v, 5.6f, 7.2f);
  s.warn_v = constrain(s.warn_v, s.cut_v, 7.6f);
}

void settingsLoad() {
  settingsDefaults(g_set);
  prefs.begin("tank", true);
  Settings tmp;
  if (prefs.getBytesLength("set") == sizeof(Settings) &&
      prefs.getBytes("set", &tmp, sizeof(tmp)) == sizeof(tmp) &&
      tmp.version == SETTINGS_VERSION) {
    g_set = tmp;
  }
  g_wifi.sta_ssid = prefs.getString("sta_ssid", "");
  g_wifi.sta_pass = prefs.getString("sta_pass", "");
  g_wifi.ap_pass = prefs.getString("ap_pass", AP_DEFAULT_PASS);
  prefs.end();
  settingsSanitize(g_set);
  if (g_wifi.ap_pass.length() < 8) g_wifi.ap_pass = AP_DEFAULT_PASS;
}

void settingsSave() {
  prefs.begin("tank", false);
  prefs.putBytes("set", &g_set, sizeof(g_set));
  prefs.end();
}

void wifiSave() {
  prefs.begin("tank", false);
  prefs.putString("sta_ssid", g_wifi.sta_ssid);
  prefs.putString("sta_pass", g_wifi.sta_pass);
  prefs.putString("ap_pass", g_wifi.ap_pass);
  prefs.end();
}

void settingsToJson(const Settings &s, JsonObject o) {
  JsonArray d = o["drive"].to<JsonArray>();
  for (const auto &c : s.drive) {
    JsonObject j = d.add<JsonObject>();
    j["center"] = c.center_us;
    j["deadband"] = c.deadband_us;
    j["span"] = c.span_us;
    j["reverse"] = c.reverse;
  }
  o["max_speed"] = s.max_speed;
  o["expo"] = s.expo;
  o["turn_rate"] = s.turn_rate;
  o["accel"] = s.accel;
  o["idle_off"] = s.idle_off;
  o["batt_scale"] = s.batt_scale;
  o["warn_v"] = s.warn_v;
  o["cut_v"] = s.cut_v;
}

void settingsFromJson(Settings &s, JsonObjectConst o) {
  JsonArrayConst d = o["drive"];
  if (d) {
    for (int i = 0; i < 2 && i < (int)d.size(); i++) {
      JsonObjectConst j = d[i];
      if (j["center"].is<int>()) s.drive[i].center_us = j["center"];
      if (j["deadband"].is<int>()) s.drive[i].deadband_us = j["deadband"];
      if (j["span"].is<int>()) s.drive[i].span_us = j["span"];
      if (j["reverse"].is<bool>()) s.drive[i].reverse = j["reverse"];
    }
  }
  if (o["max_speed"].is<float>()) s.max_speed = o["max_speed"];
  if (o["expo"].is<float>()) s.expo = o["expo"];
  if (o["turn_rate"].is<float>()) s.turn_rate = o["turn_rate"];
  if (o["accel"].is<float>()) s.accel = o["accel"];
  if (o["idle_off"].is<bool>()) s.idle_off = o["idle_off"];
  if (o["batt_scale"].is<float>()) s.batt_scale = o["batt_scale"];
  if (o["warn_v"].is<float>()) s.warn_v = o["warn_v"];
  if (o["cut_v"].is<float>()) s.cut_v = o["cut_v"];
  settingsSanitize(s);
}
