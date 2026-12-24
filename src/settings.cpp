#include "settings.h"
#include <Preferences.h>
#include "config.h"

Settings g_set;
WifiCfg g_wifi;

static Preferences prefs;

void settingsDefaults(Settings &s) {
  s.version = SETTINGS_VERSION;
  for (int i = 0; i < 2; i++) {
    s.drive[i].min_pct = 15;
    s.drive[i].power_pct = 100;
  }
  s.drive[0].reverse = false;
  s.drive[1].reverse = true;  // mirrored: right motor turns the other way
  s.max_speed = 0.7f;
  s.expo = 0.3f;
  s.turn_rate = 0.7f;
  s.accel = 4.0f;  // 0 -> full in 250 ms
  s.batt_scale = 1.0f;
  s.warn_v = 6.8f;
  s.cut_v = 6.4f;
}

void settingsSanitize(Settings &s) {
  for (auto &d : s.drive) {
    d.min_pct = constrain(d.min_pct, 0, 50);
    d.power_pct = constrain(d.power_pct, 50, 100);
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
  g_wifi.ap_name = prefs.getString("ap_name", "");
  prefs.end();
  settingsSanitize(g_set);
  if (g_wifi.ap_name.length() > 32) g_wifi.ap_name = "";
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
  prefs.putString("ap_name", g_wifi.ap_name);
  prefs.end();
}

void settingsToJson(const Settings &s, JsonObject o) {
  JsonArray d = o["drive"].to<JsonArray>();
  for (const auto &c : s.drive) {
    JsonObject j = d.add<JsonObject>();
    j["min"] = c.min_pct;
    j["power"] = c.power_pct;
    j["reverse"] = c.reverse;
  }
  o["max_speed"] = s.max_speed;
  o["expo"] = s.expo;
  o["turn_rate"] = s.turn_rate;
  o["accel"] = s.accel;
  o["batt_scale"] = s.batt_scale;
  o["warn_v"] = s.warn_v;
  o["cut_v"] = s.cut_v;
}

void settingsFromJson(Settings &s, JsonObjectConst o) {
  JsonArrayConst d = o["drive"];
  if (d) {
    for (int i = 0; i < 2 && i < (int)d.size(); i++) {
      JsonObjectConst j = d[i];
      if (j["min"].is<int>()) s.drive[i].min_pct = constrain((int)j["min"], 0, 50);
      if (j["power"].is<int>()) s.drive[i].power_pct = constrain((int)j["power"], 50, 100);
      if (j["reverse"].is<bool>()) s.drive[i].reverse = j["reverse"];
    }
  }
  if (o["max_speed"].is<float>()) s.max_speed = o["max_speed"];
  if (o["expo"].is<float>()) s.expo = o["expo"];
  if (o["turn_rate"].is<float>()) s.turn_rate = o["turn_rate"];
  if (o["accel"].is<float>()) s.accel = o["accel"];
  if (o["batt_scale"].is<float>()) s.batt_scale = o["batt_scale"];
  if (o["warn_v"].is<float>()) s.warn_v = o["warn_v"];
  if (o["cut_v"].is<float>()) s.cut_v = o["cut_v"];
  settingsSanitize(s);
}
