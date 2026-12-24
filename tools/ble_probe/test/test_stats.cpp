// g++ -std=c++17 -Wall test/test_stats.cpp -o /tmp/t && /tmp/t      (from tools/ble_probe)
#include <cstdio>
#include <cstdlib>
#include "../src/stats.h"
int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main() {
  const uint32_t ms[PHASES] = {6000, 10000, 10000, 10000, 6000};
  Track s, slow, ev;
  uint8_t n = 0;
  for (int p = 0; p < PHASES; p++) for (uint32_t t = 0; t < ms[p]; t += 10) {
    // counter, left stick, right stick with jitter, a button bit, constant, battery dropping once
    uint8_t d[6] = {n++, (uint8_t)(p == LEFT ? t / 4 : 128), (uint8_t)((p == RIGHT ? t / 5 : 128) + rand() % 2),
                    (uint8_t)(p == BUTTONS && t / 300 % 2), 7, (uint8_t)(p < RIGHT ? 90 : 89)};
    s.add((Phase)p, d, 6);
    if (t % 1000 == 0) slow.add((Phase)p, d, 6);
    if (p == BUTTONS && t % 300 == 0) ev.add((Phase)p, d + 3, 1);   // only sends when something changes
  }
  for (int p = LEFT; p <= BUTTONS; p++) for (size_t i = 0; i < 6; i++)
    CHECK(follows(s, (Phase)p, i, ms) == ((int)i == p));             // bytes 1, 2, 3 = phases 1, 2, 3
  CHECK(!follows(slow, LEFT, 0, ms) && !follows(slow, LEFT, 4, ms) && !follows(slow, RIGHT, 5, ms));
  CHECK(follows(ev, BUTTONS, 0, ms));
  Track e; uint8_t big[100] = {}; e.add(LEFT, big, 100); CHECK(e.len == MAX_LEN);
  puts(fails ? "FAILED" : "stats tests passed"); return fails != 0;
}
