// Host test: g++ -std=c++17 -I test/host -I src test/host/test_drive.cpp src/drive.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include "settings.h"
#include "drive.h"
Settings g_set;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static void run(uint32_t ms, bool allowed = true) {
  for (uint32_t t = 0; t < ms; t += 10) { g_millis += 10; drive::update(g_millis, allowed); }
}
int main() {
  memset(&g_set, 0, sizeof g_set);
  for (auto &d : g_set.drive) { d.center_us = 1500; d.span_us = 500; }
  g_set.drive[0].center_us = 1504; g_set.drive[1].reverse = true;
  g_set.max_speed = 1; g_set.turn_rate = 1; g_set.accel = 4;
  g_millis = 1000; drive::begin();
  run(20);
  CHECK(drive::status().us[0] == 1504 && drive::status().us[1] == 1500);  // neutral on boot
  CHECK(drive::status().failsafe);
  drive::arcade(0, 1); run(10);
  CHECK(drive::status().us[0] > 1504 && drive::status().us[0] < 1600);   // ramping
  for (int i = 0; i < 30; i++) { drive::arcade(0, 1); run(10); }
  CHECK(drive::status().us[0] == 2004 && drive::status().us[1] == 1000); // full fwd, R mirrored
  run(290); CHECK(!drive::status().failsafe);
  run(30); CHECK(drive::status().failsafe && drive::status().us[0] == 1504); // failsafe stop
  for (int i = 0; i < 40; i++) { drive::arcade(1, 0); run(10); }           // spin right
  CHECK(drive::status().out[0] > 0.99f && drive::status().out[1] < -0.99f);
  drive::arcade(1, 0); run(10, false);                                     // battery cutoff
  CHECK(drive::status().us[0] == 1504 && drive::status().us[1] == 1500);
  g_set.max_speed = 0.5; g_set.drive[0].deadband_us = 20;
  for (int i = 0; i < 40; i++) { drive::tank(1, 0.02f); run(10); }
  CHECK(drive::status().us[0] == 1504 + 20 + 240);
  CHECK(drive::status().us[1] < 1500 && drive::status().us[1] > 1490);
  drive::calMode(); run(10); CHECK(drive::status().cal && drive::status().us[0] == 1504);
  drive::test(1, 0.3f, 500); drive::calMode(); run(10);
  CHECK(drive::status().test && drive::status().us[1] == 1350);
  for (int i = 0; i < 60; i++) { drive::keepAlive(); drive::calMode(); run(10); }
  CHECK(!drive::status().test && drive::status().us[1] == 1500);
  drive::stop(); run(10); CHECK(drive::status().failsafe);
  g_set.idle_off = true; run(400); CHECK(drive::status().us[0] == 0 && g_duty[0] == 0);
  drive::tank(0.5f, 0.5f); run(10); CHECK(drive::status().us[0] > 1504);
  // A command stamped after the loop's `now` must not trip the failsafe; a real loss still must.
  for (uint32_t start : {g_millis, 0xFFFFFF00u, 0xFFFFFFF4u}) {             // incl. millis() wrapping
    g_millis = start; g_set.accel = 0; g_set.max_speed = 1; g_set.idle_off = false;
    drive::tank(1, 1); run(10); CHECK(drive::status().us[0] == 2004);
    for (uint32_t late : {1, 2, 20}) {
      uint32_t now = g_millis + 10; g_millis = now + late;
      drive::tank(1, 1); drive::update(now, true);
      CHECK(!drive::status().failsafe && drive::status().us[0] == 2004);
    }
    drive::tank(1, 1); run(300); CHECK(!drive::status().failsafe);
    g_millis += 1; drive::update(g_millis, true);
    CHECK(drive::status().failsafe && drive::status().us[0] == 1504 && drive::status().us[1] == 1500);
  }
  printf(fails ? "%d FAILED\n" : "all drive tests passed\n", fails);
  return fails != 0;
}
