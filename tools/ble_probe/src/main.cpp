// Bluetooth Low Energy controller probe for a bare ESP32-C3 Super Mini.
//
// Question: does the 8BitDo Ultimate 2 Bluetooth (model 80ND) send its sticks or buttons over BLE?
// Its gamepad connection is Bluetooth Classic, which the C3 can't receive, but it was also seen
// advertising a BLE device "80ND" with a private service (0xFF10).
//
// It connects, listens to everything that can be read or subscribed to, asks you to move the
// controls, and prints a verdict. It never writes data to the controller (apart from the standard
// "send me updates" switch): writing to an unknown service could change its settings.
// Finds any standard BLE gamepad too, so an Xbox controller is a good cross-check.
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <map>
#include "stats.h"

static const uint32_t PHASE_MS[PHASES] = {6000, 10000, 10000, 10000, 6000};
static const char *ASK[PHASES] = {
    "Put the controller down. Don't touch it.",
    "Move the LEFT stick in big circles, keep going.",
    "Move the RIGHT stick in big circles, keep going.",
    "Press A, B, X, Y, the D-pad and the triggers, over and over.",
    "Put the controller down again. Don't touch it."};
static const NimBLEUUID HID((uint16_t)0x1812);

static SemaphoreHandle_t lock;             // guards streams, phase and found
static std::map<uint16_t, Track> streams;  // by characteristic handle
static int phase = -1;
static uint32_t shown = 0;
static bool found = false;
static std::map<std::string, String> heard;  // every BLE device in this scan: address -> line to print
static std::map<std::string, int> strength;
static NimBLEAdvertisedDevice target;

static String hex(const uint8_t *d, size_t n) {
  String s;
  char b[4];
  for (size_t i = 0; i < n; i++) {
    snprintf(b, sizeof b, "%02x ", d[i]);
    s += b;
  }
  return s;
}

static void record(uint16_t handle, const uint8_t *d, size_t n) {
  String line;
  xSemaphoreTake(lock, portMAX_DELAY);
  if (phase >= 0 && streams[handle].add((Phase)phase, d, n) && millis() - shown > 150) {
    shown = millis();
    line = "    [" + String(handle) + "] " + hex(d, n);
  }
  xSemaphoreGive(lock);
  if (line.length()) Serial.println(line);
}

static void onNotify(NimBLERemoteCharacteristic *c, uint8_t *d, size_t n, bool) { record(c->getHandle(), d, n); }

struct ScanCb : NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice *d) override {
    std::string name = d->getName(), addr = d->getAddress().toString();
    bool mine = name.find("80ND") != std::string::npos || name.find("8BitDo") != std::string::npos ||
                strncasecmp(addr.c_str(), "e4:17:d8", 8) == 0;
    bool pad = d->isAdvertisingService(HID) || (d->haveAppearance() && d->getAppearance() == 0x03c4);
    if (!mine && !pad) {
      xSemaphoreTake(lock, portMAX_DELAY);
      if (heard.size() < 100 || heard.count(addr)) {
        heard[addr] = String(d->getRSSI()) + " dBm  \"" + name.c_str() + "\"  " + hex(d->getPayload().data(), d->getPayload().size());
        strength[addr] = d->getRSSI();
      }
      xSemaphoreGive(lock);
      return;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    bool first = !found;
    if (first) {
      target = *d;
      found = true;
    }
    xSemaphoreGive(lock);
    if (first) NimBLEDevice::getScan()->stop();
  }
} scanCb;

static bool scan() {
  Serial.println("\nLooking for the controller. Turn off Bluetooth on your phone and anything else it's paired");
  Serial.println("with, slide its switch to Bluetooth, and turn it on. If nothing shows up, hold its pair button.");
  found = false;
  heard.clear();
  strength.clear();
  auto *s = NimBLEDevice::getScan();
  s->setScanCallbacks(&scanCb, false);
  s->setActiveScan(true);
  s->setMaxResults(0);
  s->start(20000);
  while (s->isScanning()) delay(50);
  if (!found) {
    // Hearing other devices proves the radio works. Only close ones are listed.
    xSemaphoreTake(lock, portMAX_DELAY);
    Serial.printf("Controller not found in 20 s. Other BLE devices heard: %u%s\n", (unsigned)heard.size(),
                  heard.empty() ? " (is the radio working?)" : "");
    for (auto &h : heard)
      if (strength[h.first] > -55) Serial.println("  close by: " + h.second);
    xSemaphoreGive(lock);
    return false;
  }
  Serial.printf("Found \"%s\"  signal %d dBm  %s\n", target.getName().c_str(), target.getRSSI(),
                target.isConnectable() ? "connectable" : "NOT connectable");
  Serial.println("  advert: " + hex(target.getPayload().data(), target.getPayload().size()));
  return true;
}

enum Result { LOST, NO, YES };

// Listen to everything on the open connection while the user follows the instructions.
static Result listen(NimBLEClient *c) {
  std::vector<NimBLERemoteCharacteristic *> readable;
  std::map<uint16_t, std::string> names;
  bool hid = false;
  xSemaphoreTake(lock, portMAX_DELAY);
  streams.clear();
  phase = -1;
  xSemaphoreGive(lock);

  Serial.println("Services:");
  for (auto *s : c->getServices(true)) {
    Serial.printf("  %s\n", s->getUUID().toString().c_str());
    if (s->getUUID() == HID) hid = true;
    for (auto *ch : s->getCharacteristics(true)) {
      uint16_t h = ch->getHandle();
      names[h] = s->getUUID().toString() + " / " + ch->getUUID().toString();
      Serial.printf("    [%u] %s%s%s%s", h, ch->getUUID().toString().c_str(), ch->canRead() ? " read" : "",
                    ch->canNotify() || ch->canIndicate() ? " updates" : "",
                    ch->canWrite() || ch->canWriteNoResponse() ? " write(not used)" : "");
      if (ch->canRead()) {
        NimBLEAttValue v = ch->readValue();
        if (v.size()) Serial.print("  = " + hex(v.data(), v.size()));
        else Serial.printf("  (nothing read, code %d)", c->getLastError());
        readable.push_back(ch);
      }
      if (ch->canNotify() || ch->canIndicate())
        Serial.print(ch->subscribe(ch->canNotify(), onNotify) ? "  subscribed" : "  SUBSCRIBE REFUSED");
      Serial.println();
    }
  }
  if (!c->isConnected()) return LOST;
  Serial.printf("Standard gamepad service: %s\n", hid ? "yes" : "no");

  uint32_t ms[PHASES] = {};
  for (int p = 0; p < PHASES; p++) {
    Serial.printf("\n>>> %d/%d  %s  (starts in 3 s)\n", p + 1, PHASES, ASK[p]);
    delay(3000);
    Serial.println("    go");
    xSemaphoreTake(lock, portMAX_DELAY);
    phase = p;
    xSemaphoreGive(lock);
    uint32_t t0 = millis();
    while (millis() - t0 < PHASE_MS[p]) {
      for (auto *ch : readable) {  // values that only change when read
        if (!c->isConnected()) return LOST;
        NimBLEAttValue v = ch->readValue();
        if (v.size()) record(ch->getHandle(), v.data(), v.size());
      }
      if (!c->isConnected()) return LOST;
      delay(20);
    }
    ms[p] = millis() - t0;
    xSemaphoreTake(lock, portMAX_DELAY);
    phase = -1;
    xSemaphoreGive(lock);
  }

  static const char *WHAT[PHASES] = {"", "left stick", "right stick", "buttons", ""};
  bool any = false;
  Serial.println("\nResults:");
  xSemaphoreTake(lock, portMAX_DELAY);
  for (auto &e : streams) {
    const Track &s = e.second;
    Serial.printf("  [%u] %s: packets", e.first, names[e.first].c_str());
    for (auto n : s.packets) Serial.printf(" %u", (unsigned)n);
    Serial.println();
    for (int p = LEFT; p <= BUTTONS; p++)
      for (size_t i = 0; i < s.len; i++)
        if (follows(s, (Phase)p, i, ms)) {
          Serial.printf("      byte %u follows the %s\n", (unsigned)i, WHAT[p]);
          any = true;
        }
  }
  if (streams.empty()) Serial.println("  no data at all");
  xSemaphoreGive(lock);
  return any ? YES : NO;
}

static Result probe() {
  auto *c = NimBLEDevice::createClient();
  c->setConnectTimeout(8000);
  Result r = LOST;
  if (!c->connect(&target)) {
    Serial.printf("Couldn't connect (code %d).\n", c->getLastError());
  } else {
    Serial.println("Connected, not paired.");
    r = listen(c);
    if (r == NO) {
      // Some devices only show or send their data once the link is encrypted.
      Serial.println("\nNothing yet. Pairing, then once more.");
      if (c->secureConnection()) {
        Serial.println("Paired.");
        r = listen(c);
      } else {
        Serial.printf("Pairing refused (code %d).\n", c->getLastError());
        if (!c->isConnected()) Serial.println("It also hung up.");
      }
    }
  }
  NimBLEDevice::deleteClient(c);
  return r;
}

void setup() {
  Serial.begin(115200);
  lock = xSemaphoreCreateMutex();
  NimBLEDevice::init("");
  NimBLEDevice::setSecurityAuth(true, false, true);  // bond, no PIN, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
}

void loop() {
  Serial.println("\n=== BLE controller probe, starting in 10 s ===");
  delay(10000);
  while (!scan()) {}
  Result r = probe();
  Serial.println("\n==================================================");
  if (r == YES) Serial.println("VERDICT: YES, controls come through over BLE. The C3 may be able to use it.");
  else if (r == NO) Serial.println("VERDICT: NO, connected fine but nothing followed the sticks or buttons.");
  else Serial.println("VERDICT: NONE, the connection failed or dropped. Try again a few times.");
  Serial.println("Copy everything above into the firmware thread.");
  Serial.println("It runs again in 30 s. Unplug the board to stop.");
  Serial.println("==================================================");
  delay(20000);
}
