#include "net.h"
#include <ArduinoJson.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WiFi.h>
#include "arm.h"
#include "battery.h"
#include "config.h"
#include "drive.h"
#include "index_html.h"
#include "ota_check.h"
#include "settings.h"

namespace net {

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");

struct Msg {
  uint16_t len;
  char buf[384];
};
static QueueHandle_t rxq;

static String apSsid;
static bool staMode = false;
static uint32_t lastStatus = 0, lastCleanup = 0, rebootAt = 0;
static volatile int nClients = 0;
static volatile bool clientsChanged = false;

// ---- outgoing -------------------------------------------------------------------

static void sendCfg(AsyncWebSocketClient *to) {
  JsonDocument doc;
  doc["t"] = "cfg";
  doc["fw"] = FW_VERSION;
  doc["arm"] = arm::enabled;
  settingsToJson(g_set, doc["cfg"].to<JsonObject>());
  JsonObject w = doc["wifi"].to<JsonObject>();
  w["mode"] = staMode ? "sta" : "ap";
  w["ap_ssid"] = apSsid;
  w["sta_ssid"] = g_wifi.sta_ssid;
  w["ip"] = staMode ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  String s;
  serializeJson(doc, s);
  if (to) to->text(s);
  else ws.textAll(s);
}

static void reply(const char *msg, bool ok = true) {
  JsonDocument doc;
  doc["t"] = "msg";
  doc["ok"] = ok;
  doc["text"] = msg;
  String s;
  serializeJson(doc, s);
  ws.textAll(s);
}

static void sendStatus() {
  drive::Status d = drive::status();
  JsonDocument doc;
  doc["t"] = "st";
  doc["v"] = serialized(String(g_batt.volts(), 2));
  doc["pct"] = g_batt.percent();
  doc["b"] = g_batt.stateName();
  JsonArray us = doc["us"].to<JsonArray>();
  us.add(d.us[0]);
  us.add(d.us[1]);
  JsonArray o = doc["o"].to<JsonArray>();
  o.add(serialized(String(d.out[0], 2)));
  o.add(serialized(String(d.out[1], 2)));
  doc["fs"] = d.failsafe;
  doc["cal"] = d.cal;
  doc["test"] = d.test;
  doc["n"] = nClients;
  if (staMode) doc["rssi"] = WiFi.RSSI();
  doc["up"] = millis() / 1000;
  String s;
  serializeJson(doc, s);
  ws.textAll(s);
}

// ---- incoming -------------------------------------------------------------------

bool handle(const char *json, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  const char *t = doc["t"] | "";

  if (!strcmp(t, "d")) {
    drive::arcade(doc["x"] | 0.0f, doc["y"] | 0.0f);
  } else if (!strcmp(t, "k")) {
    drive::tank(doc["l"] | 0.0f, doc["r"] | 0.0f);
  } else if (!strcmp(t, "p")) {
    drive::keepAlive();
  } else if (!strcmp(t, "stop")) {
    drive::stop();
  } else if (!strcmp(t, "cal")) {
    drive::calMode();
  } else if (!strcmp(t, "test")) {
    drive::test(doc["ch"] | 0, doc["v"] | 0.0f, doc["ms"] | 800);
  } else if (!strcmp(t, "arm")) {
    float v[arm::JOINT_COUNT] = {};
    JsonArrayConst a = doc["v"];
    for (int i = 0; i < arm::JOINT_COUNT && i < (int)a.size(); i++) v[i] = a[i] | 0.0f;
    arm::rates(v);
  } else if (!strcmp(t, "set")) {
    settingsFromJson(g_set, doc["cfg"].as<JsonObjectConst>());
    sendCfg(nullptr);
  } else if (!strcmp(t, "save")) {
    settingsSave();
    reply("Settings saved");
  } else if (!strcmp(t, "load")) {
    settingsLoad();
    sendCfg(nullptr);
    reply("Reverted to saved settings");
  } else if (!strcmp(t, "defaults")) {
    settingsDefaults(g_set);
    sendCfg(nullptr);
    reply("Defaults loaded (not saved yet)");
  } else if (!strcmp(t, "bcal")) {
    bool ok = g_batt.calibrate(doc["v"] | 0.0f);
    if (ok) sendCfg(nullptr);
    reply(ok ? "Battery calibrated (press Save to keep it)"
             : "Calibration refused: need a pack connected and a reading within 20%",
          ok);
  } else if (!strcmp(t, "wifi")) {
    String ap = doc["ap_pass"] | "";
    if (ap.length() && ap.length() < 8) {
      reply("AP password needs at least 8 characters", false);
      return true;
    }
    if (doc["ssid"].is<const char *>()) g_wifi.sta_ssid = doc["ssid"].as<const char *>();
    if (doc["pass"].is<const char *>()) g_wifi.sta_pass = doc["pass"].as<const char *>();
    if (ap.length()) g_wifi.ap_pass = ap;
    wifiSave();
    reply("Wi-Fi saved, rebooting...");
    requestReboot(1000);
  } else if (!strcmp(t, "reboot")) {
    reply("Rebooting...");
    requestReboot();
  } else if (!strcmp(t, "hello")) {
    sendCfg(nullptr);
  } else {
    return false;
  }
  return true;
}

static void onWs(AsyncWebSocket *, AsyncWebSocketClient *c, AwsEventType type, void *arg,
                 uint8_t *data, size_t len) {
  switch (type) {
    case WS_EVT_CONNECT:
      c->setCloseClientOnQueueFull(false);
      nClients = ws.count();
      clientsChanged = true;
      break;
    case WS_EVT_DISCONNECT:
      nClients = ws.count();
      clientsChanged = true;
      break;
    case WS_EVT_DATA: {
      auto *info = (AwsFrameInfo *)arg;
      if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT &&
          len < sizeof(Msg::buf)) {
        Msg m;
        m.len = len;
        memcpy(m.buf, data, len);
        xQueueSend(rxq, &m, 0);  // drop if full: the next one is 50 ms away
      }
      break;
    }
    default:
      break;
  }
}

// ---- firmware update over Wi-Fi ---------------------------------------------------
// POST /update, multipart file, header X-Pass = the tank's Wi-Fi password. The new firmware goes
// into the spare app slot and is only started once it has arrived whole and been verified.

static OtaCheck otaCheck(FW_MARKER);
static AsyncWebServerRequest *otaReq = nullptr;  // the one upload in progress
static volatile bool otaBusy = false;
static bool otaDone = false;  // new firmware in place: stay busy (no driving) until the restart
static const char *otaError = nullptr;

static void otaFail(const char *why) {
  otaError = why;
  Update.abort();
  otaBusy = false;  // otaReq stays, so the rest of this upload is ignored
}

static void onUpload(AsyncWebServerRequest *r, const String &, size_t index, uint8_t *data, size_t len, bool final) {
  if (index == 0 && !otaReq && !otaDone) {
    otaReq = r;
    otaError = nullptr;
    otaCheck.reset();
    r->onDisconnect([r]() {
      if (otaReq != r) return;
      otaReq = nullptr;
      if (otaDone) return;
      if (otaBusy) Update.abort();
      otaBusy = false;
    });
    drive::Status d = drive::status();
    if (!r->hasHeader("X-Pass") || r->header("X-Pass") != g_wifi.ap_pass) {
      otaError = "Wrong password";
    } else if (d.out[0] != 0 || d.out[1] != 0) {
      otaError = "Stop the tank first";
    } else if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      otaError = "No room for the update";
    } else {
      otaBusy = true;
      drive::stop();
    }
  }
  if (otaReq != r || otaError) return;
  bool before = otaCheck.headReady();
  otaCheck.feed(data, len);
  if (!before && otaCheck.headReady() && !otaCheck.isApp()) return otaFail("Not a tank firmware file (use firmware.bin)");
  if (len && Update.write(data, len) != len) return otaFail("Writing failed");
  if (final) {
    if (!otaCheck.isApp()) return otaFail("Not a tank firmware file (use firmware.bin)");
    if (!otaCheck.rightTank()) return otaFail("This firmware is for a different tank version");
    if (!Update.end(true)) return otaFail("The file is damaged");
    otaDone = true;
    requestReboot(1500);
  }
}

static void onUpdateDone(AsyncWebServerRequest *r) {
  const char *err = otaReq != r ? "No file, or another update is running" : otaError ? otaError : otaDone ? nullptr : "Incomplete file";
  r->send(err ? 400 : 200, "text/plain", err ? err : "Updated, restarting");
}

bool updating() { return otaBusy; }

// ---- setup ----------------------------------------------------------------------

static void startAp() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char ssid[32];
  snprintf(ssid, sizeof(ssid), "%s%02X%02X", AP_SSID_PREFIX, mac[4], mac[5]);
  apSsid = ssid;
  WiFi.mode(WIFI_AP);
  WiFi.softAP(ssid, g_wifi.ap_pass.c_str(), 6, 0, 4);
  WiFi.setTxPower(WIFI_TX_POWER);
  staMode = false;
}

void begin() {
  rxq = xQueueCreate(8, sizeof(Msg));
  WiFi.persistent(false);
  WiFi.setSleep(false);  // lowest latency; ~20 mA more

  if (g_wifi.sta_ssid.length()) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(MDNS_NAME);
    WiFi.begin(g_wifi.sta_ssid.c_str(), g_wifi.sta_pass.c_str());
    WiFi.setTxPower(WIFI_TX_POWER);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < STA_CONNECT_MS) {
      digitalWrite(PIN_LED, ((millis() / 100) % 2) ^ LED_ACTIVE_LOW);
      delay(20);
    }
    staMode = WiFi.status() == WL_CONNECTED;
    if (!staMode) {
      WiFi.disconnect(true);
      Serial.println("Home Wi-Fi not reachable, starting the access point");
    }
  }
  if (!staMode) startAp();
  // Still compute the AP name for display even in STA mode.
  if (staMode) {
    uint8_t mac[6];
    WiFi.macAddress(mac);
    char ssid[32];
    snprintf(ssid, sizeof(ssid), "%s%02X%02X", AP_SSID_PREFIX, mac[4], mac[5]);
    apSsid = ssid;
  }

  if (MDNS.begin(MDNS_NAME)) MDNS.addService("http", "tcp", 80);

  ws.onEvent(onWs);
  server.addHandler(&ws);
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *r) {
    AsyncWebServerResponse *res =
        r->beginResponse(200, "text/html", INDEX_HTML_GZ, INDEX_HTML_GZ_LEN);
    res->addHeader("Content-Encoding", "gzip");
    res->addHeader("Cache-Control", "no-cache");
    r->send(res);
  });
  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest *r) {
    drive::Status d = drive::status();
    char b[160];
    snprintf(b, sizeof(b), "{\"v\":%.2f,\"b\":\"%s\",\"us\":[%d,%d],\"fs\":%d,\"n\":%d}",
             g_batt.volts(), g_batt.stateName(), d.us[0], d.us[1], d.failsafe, nClients);
    r->send(200, "application/json", b);
  });
  server.on("/update", HTTP_POST, onUpdateDone, onUpload);
  server.onNotFound([](AsyncWebServerRequest *r) { r->redirect("/"); });
  server.begin();
  Serial.println(summary());
}

void poll(uint32_t now) {
  Msg m;
  while (xQueueReceive(rxq, &m, 0) == pdTRUE) handle(m.buf, m.len);

  if (clientsChanged) {
    clientsChanged = false;
    if (nClients == 0) drive::stop();  // last phone gone: stop now, not in 300 ms
    else sendCfg(nullptr);
  }
  if (now - lastStatus >= STATUS_MS) {
    lastStatus = now;
    if (nClients) sendStatus();
  }
  if (now - lastCleanup > 2000) {
    lastCleanup = now;
    ws.cleanupClients(4);
  }
  if (rebootAt && (int32_t)(now - rebootAt) > 0) {
    drive::stop();
    ESP.restart();
  }
}

int clients() { return nClients; }

String summary() {
  if (staMode)
    return "Wi-Fi: joined \"" + g_wifi.sta_ssid + "\", http://" + WiFi.localIP().toString() +
           "  (http://" + MDNS_NAME + ".local)";
  return "Wi-Fi: access point \"" + apSsid + "\" (password \"" + g_wifi.ap_pass +
         "\"), http://" + WiFi.softAPIP().toString();
}

void requestReboot(uint32_t delayMs) { rebootAt = millis() + delayMs; }

}  // namespace net
