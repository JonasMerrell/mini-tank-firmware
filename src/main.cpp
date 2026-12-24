// Mini Tank firmware: ESP32-C3 Super Mini or ESP32 DevKit V1, two N20 gear
// motors on a TB6612FNG, phone control over Wi-Fi + WebSocket. See README.md.
#include <Arduino.h>
#include "arm.h"
#include "battery.h"
#include "config.h"
#include "drive.h"
#include "net.h"
#include "settings.h"

static void led(bool on) { digitalWrite(PIN_LED, on ^ LED_ACTIVE_LOW); }

// LED: fast blink = battery cutoff, double blink = low battery,
// slow blink = waiting for a phone, solid = phone connected.
static void updateLed(uint32_t now) {
  BattState b = g_batt.state();
  bool on;
  if (b == BattState::Cutoff) {
    on = (now / 100) % 2;
  } else if (b == BattState::Warn) {
    uint32_t p = now % 1200;
    on = p < 100 || (p > 250 && p < 350);
  } else if (net::clients() == 0) {
    on = (now % 1000) < 500;
  } else {
    on = !drive::status().failsafe || (now % 2000) < 1800;  // short dip = idle
  }
  led(on);
}

// ---- serial console ---------------------------------------------------------------

static void printStatus() {
  drive::Status d = drive::status();
  Serial.printf("battery %.2f V (%d%%, %s, adc %.3f V)  out L %d%% R %d%%  %s  phones %d\n",
                g_batt.volts(), g_batt.percent(), g_batt.stateName(), g_batt.rawAdcVolts(), d.pct[0],
                d.pct[1], d.failsafe ? "failsafe" : "driving",
                net::clients());
  for (int i = 0; i < 2; i++) {
    const auto &c = g_set.drive[i];
    Serial.printf("  %c: start %d%%, power %d%%, %s\n", i ? 'R' : 'L', c.min_pct,
                  c.power_pct, c.reverse ? "reversed" : "normal");
  }
  Serial.printf("  max %.2f expo %.2f turn %.2f accel %.1f warn %.2f cut %.2f\n",
                g_set.max_speed, g_set.expo, g_set.turn_rate, g_set.accel,
                g_set.warn_v, g_set.cut_v);
  Serial.println("  " + net::summary());
}

static void printHelp() {
  Serial.println(
      "commands:\n"
      "  status                  battery, outputs, settings\n"
      "  power L|R <50-100>      turn one side down to drive straight\n"
      "  rev L|R 0|1             reverse a track\n"
      "  start L|R <0-50>        smallest output that still turns the track\n"
      "  test L|R <-1..1>        run one track for 1 s (needs repeated 'test' or a phone)\n"
      "  save | load | defaults  NVS settings\n"
      "  wifi <ssid> [pass]      join a home network on next boot\n"
      "  wifi off                AP only\n"
      "  appass <password>       AP password (8+ chars)\n"
      "  name <name> | name off  AP name (up to 32 chars; off = MiniTank-XXXX)\n"
      "  reboot\n"
      "  {json}                  any WebSocket message, e.g. {\"t\":\"set\",\"cfg\":{\"max_speed\":0.5}}");
}

static int sideArg(const String &s) {
  if (s.equalsIgnoreCase("L")) return 0;
  if (s.equalsIgnoreCase("R")) return 1;
  return -1;
}

static void serialCommand(String line) {
  line.trim();
  if (!line.length()) return;
  if (line[0] == '{') {
    Serial.println(net::handle(line.c_str(), line.length()) ? "ok" : "bad json/command");
    return;
  }
  String args[3];
  int n = 0, from = 0;
  while (n < 3 && from < (int)line.length()) {
    int sp = line.indexOf(' ', from);
    if (sp < 0 || n == 2) sp = line.length();
    args[n++] = line.substring(from, sp);
    from = sp + 1;
  }
  const String &cmd = args[0];
  int side = sideArg(args[1]);
  if (cmd == "help" || cmd == "?") {
    printHelp();
  } else if (cmd == "status") {
    printStatus();
  } else if (cmd == "power" && side >= 0 && n == 3) {
    g_set.drive[side].power_pct = constrain(args[2].toInt(), 50, 100);
    settingsSanitize(g_set);
    printStatus();
  } else if (cmd == "rev" && side >= 0 && n == 3) {
    g_set.drive[side].reverse = args[2].toInt() != 0;
    printStatus();
  } else if (cmd == "start" && side >= 0 && n == 3) {
    g_set.drive[side].min_pct = constrain(args[2].toInt(), 0, 50);
    settingsSanitize(g_set);
    printStatus();
  } else if (cmd == "test" && side >= 0 && n == 3) {
    drive::test(side, args[2].toFloat(), 1000);
  } else if (cmd == "save") {
    settingsSave();
    Serial.println("saved");
  } else if (cmd == "load") {
    settingsLoad();
    printStatus();
  } else if (cmd == "defaults") {
    settingsDefaults(g_set);
    Serial.println("defaults loaded (not saved)");
  } else if (cmd == "wifi" && n >= 2) {
    g_wifi.sta_ssid = args[1] == "off" ? "" : args[1];
    g_wifi.sta_pass = n == 3 ? args[2] : "";
    wifiSave();
    Serial.println("Wi-Fi saved; reboot to apply");
  } else if (cmd == "appass" && n >= 2) {
    String p = line.substring(7);
    p.trim();
    if (p.length() < 8) {
      Serial.println("needs 8+ characters");
    } else {
      g_wifi.ap_pass = p;
      wifiSave();
      Serial.println("AP password saved; reboot to apply");
    }
  } else if (cmd == "name" && n >= 2) {
    String s = line.substring(5);
    s.trim();
    if (s.length() > 32) {
      Serial.println("up to 32 characters");
    } else {
      g_wifi.ap_name = s == "off" ? "" : s;
      wifiSave();
      Serial.println("AP name saved; reboot to apply");
    }
  } else if (cmd == "reboot") {
    net::requestReboot(100);
  } else {
    Serial.println("? (type help)");
  }
}

static void pollSerial() {
  static String buf;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      serialCommand(buf);
      buf = "";
    } else if (buf.length() < 300) {
      buf += c;
    }
  }
}

// ---- main ----------------------------------------------------------------------

void setup() {
  // Motors first: outputs defined within a few ms of boot, before anything slow.
  settingsLoad();
  drive::begin();
  arm::begin();  // no-op on the pins unless ENABLE_ARM

  pinMode(PIN_LED, OUTPUT);
  led(true);
  Serial.begin(115200);
  g_batt.begin();
  delay(200);
  Serial.printf("\nMini Tank firmware %s\n", FW_VERSION);
#if CONFIG_IDF_TARGET_ESP32
  Serial.println("board: " BOARD_NAME);
#endif

  net::begin();
  printStatus();
  Serial.println("type 'help' for commands");
}

void loop() {
  static uint32_t nextTick = 0;
  uint32_t now = millis();

  pollSerial();
  net::poll(now);
  g_batt.update(now);

  if ((int32_t)(now - nextTick) >= 0) {
    nextTick = now + 1000 / CONTROL_HZ;
    bool allowed = g_batt.driveAllowed();
    drive::update(now, allowed, g_batt.volts());
    arm::update(now, allowed && g_batt.state() != BattState::Warn);
    updateLed(now);
  }
  delay(1);
}
