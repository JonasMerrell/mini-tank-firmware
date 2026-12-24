// Decides whether a stream of byte packets follows the controller's sticks and buttons.
// No Arduino code in here, so the host test can use it.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum Phase { STILL1, LEFT, RIGHT, BUTTONS, STILL2, PHASES };
constexpr size_t MAX_LEN = 64;

struct Track {  // one characteristic's data
  uint8_t last[MAX_LEN];
  size_t len = 0;
  uint32_t packets[PHASES] = {};
  uint32_t moved[PHASES][MAX_LEN] = {};  // total movement of each byte during each phase

  // Returns true if the data differs from the packet before.
  bool add(Phase p, const uint8_t *d, size_t n) {
    if (n > MAX_LEN) n = MAX_LEN;
    bool first = !len, diff = !first && (n != len || memcmp(d, last, n));
    // The jump since the phase before (a stick springing back) isn't movement in this phase.
    if (packets[p]++)
      for (size_t i = 0; i < n && i < len; i++) moved[p][i] += d[i] > last[i] ? d[i] - last[i] : last[i] - d[i];
    memcpy(last, d, n);
    len = n;
    return diff;
  }
};

// A byte follows the controls if it moves clearly more per second in phase p than while nothing is
// touched. Counters and timers move just as much in the still phases, so they don't count.
inline bool follows(const Track &s, Phase p, size_t i, const uint32_t ms[PHASES]) {
  if (!ms[p] || !ms[STILL1] || !ms[STILL2]) return false;
  float a = s.moved[STILL1][i] * 1000.0f / ms[STILL1], b = s.moved[STILL2][i] * 1000.0f / ms[STILL2];
  float still = a > b ? a : b, now = s.moved[p][i] * 1000.0f / ms[p];
  return s.moved[p][i] >= 4 && now > 4 * still + 0.3f;
}
