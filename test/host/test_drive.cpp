// Host test: g++ -std=c++17 -I test/host -I src test/host/test_drive.cpp src/drive.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include "config.h"
#include "settings.h"
#include "drive.h"
Settings g_set;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static float packV = 6.0f;
static void run(uint32_t ms, bool allowed = true) {
  for (uint32_t t = 0; t < ms; t += 10) { g_millis += 10; drive::update(g_millis, allowed, packV); }
}
// Average voltage across a motor as a fraction of VM, from the pin states.
static float pin(int p) { return g_att[p] ? g_duty[g_att[p] - 1] / 1024.0f : g_pin[p]; }
static float left() { return pin(PIN_L_IN1) - pin(PIN_L_IN2); }
static float right() { return pin(PIN_R_IN1) - pin(PIN_R_IN2); }
static bool near(float a, float b) { return fabsf(a - b) < 0.01f; }
// loop() reads `now` before net::poll handles commands, so a command can be stamped later than `now`.
template <class F> static void lateCmd(F cmd, uint32_t lateMs) {
  uint32_t now = g_millis + 10;
  g_millis = now + lateMs; cmd(); drive::update(now, true, packV);
}
int main() {
  memset(&g_set, 0, sizeof g_set);
  for (auto &d : g_set.drive) d.power_pct = 100;
  g_set.drive[1].reverse = true;
  g_set.max_speed = 1; g_set.turn_rate = 1; g_set.accel = 4;
  g_millis = 1000; drive::begin();
  CHECK(g_pin[PIN_STBY] == 0);
  run(20);
  CHECK(left() == 0 && right() == 0 && g_pin[PIN_STBY] == 0);              // off on boot
  CHECK(drive::status().failsafe);
  drive::arcade(0, 1); run(10);
  CHECK(left() > 0 && left() < 0.2f && g_pin[PIN_STBY] == 1);              // ramping
  for (int i = 0; i < 30; i++) { drive::arcade(0, 1); run(10); }
  CHECK(near(left(), 1) && near(right(), -1));                             // full fwd, R mirrored
  packV = 8.4f; drive::arcade(0, 1); run(10);
  CHECK(near(left(), 6 / 8.4f) && near(right(), -6 / 8.4f));               // capped at 6 V
  packV = 0; drive::arcade(0, 1); run(10);
  CHECK(near(left(), 6 / 8.4f));                                           // no reading: assume full
  packV = 6; drive::arcade(0, 1); run(290); CHECK(!drive::status().failsafe);
  run(30); CHECK(drive::status().failsafe && left() == 0 && g_pin[PIN_STBY] == 0);  // failsafe
  for (int i = 0; i < 40; i++) { drive::arcade(1, 0); run(10); }           // spin right
  CHECK(near(left(), 1) && near(right(), 1));
  drive::arcade(1, 0); run(10, false);                                     // battery cutoff
  CHECK(left() == 0 && right() == 0 && g_pin[PIN_STBY] == 0);
  for (int i = 0; i < 40; i++) { drive::tank(-1, -1); run(10); }
  CHECK(near(left(), -1) && near(right(), 1));                             // reverse
  g_set.max_speed = 0.5f; g_set.drive[0].min_pct = 20; g_set.drive[1].power_pct = 80;
  for (int i = 0; i < 40; i++) { drive::tank(1, 1); run(10); }
  CHECK(near(left(), 0.6f) && near(right(), -0.4f));                       // start offset, power
  drive::test(1, 0.3f, 500); run(10);
  CHECK(drive::status().test && left() == 0 && near(right(), -0.24f));
  for (int i = 0; i < 60; i++) { drive::keepAlive(); run(10); }
  CHECK(!drive::status().test);
  drive::stop(); run(10); CHECK(drive::status().failsafe && left() == 0 && right() == 0);
  // Commands stamped after the loop's `now` must not trip the failsafe.
  for (uint32_t start : {g_millis, 0xFFFFFF00u, 0xFFFFFFF4u}) {            // incl. millis() wrapping
    g_millis = start; g_set.max_speed = 1; g_set.accel = 0;
    drive::tank(1, 1); run(10); CHECK(left() > 0.9f);
    for (uint32_t late : {1, 2, 20}) {
      lateCmd([] { drive::tank(1, 1); }, late);
      CHECK(!drive::status().failsafe && left() > 0.9f && g_pin[PIN_STBY] == 1);
      lateCmd([] { drive::keepAlive(); }, late);
      CHECK(!drive::status().failsafe && left() > 0.9f && g_pin[PIN_STBY] == 1);
      lateCmd([] { drive::test(0, 0.5f, 5); }, late);             // over by the next command
      CHECK(!drive::status().failsafe && drive::status().test && left() > 0.5f);
    }
    // A real loss still stops: on at exactly 300 ms, off just after, and it stays off.
    drive::tank(1, 1); run(300); CHECK(!drive::status().failsafe && left() > 0.9f);
    g_millis += 1; drive::update(g_millis, true, packV);
    CHECK(drive::status().failsafe && left() == 0 && right() == 0 && g_pin[PIN_STBY] == 0);
    run(500); CHECK(drive::status().failsafe && left() == 0 && g_pin[PIN_STBY] == 0);
  }
  printf(fails ? "%d FAILED\n" : "all drive tests passed\n", fails);
  return fails != 0;
}
