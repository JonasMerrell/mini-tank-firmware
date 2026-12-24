#include "drive.h"
#include "config.h"
#include "servo_out.h"
#include "settings.h"

namespace drive {

static ServoOut servos[2] = {ServoOut(PIN_DRIVE_L, LEDC_CH_DRIVE_L),
                             ServoOut(PIN_DRIVE_R, LEDC_CH_DRIVE_R)};

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
// Shared with input tasks (guarded by mux).
static float target[2] = {0, 0};
static uint32_t lastCmdMs = 0;
static bool haveCmd = false;
static uint32_t calUntil = 0;
static int testCh = -1;
static float testV = 0;
static uint32_t testUntil = 0;
// Loop-only state.
static float cur[2] = {0, 0};
static uint32_t lastUpdate = 0, stoppedSince = 0;
static Status st = {};

static float expo(float v) {
  float e = g_set.expo;
  return (1.0f - e) * v + e * v * v * v;
}

static float clamp1(float v) { return v > 1 ? 1 : (v < -1 ? -1 : v); }

static void setTarget(float l, float r) {
  portENTER_CRITICAL(&mux);
  target[0] = l;
  target[1] = r;
  lastCmdMs = millis();
  haveCmd = true;
  portEXIT_CRITICAL(&mux);
}

void begin() {
  for (int i = 0; i < 2; i++) servos[i].begin(g_set.drive[i].center_us);
  lastUpdate = millis();
}

void arcade(float x, float y) {
  x = expo(clamp1(x)) * g_set.turn_rate;
  y = expo(clamp1(y));
  float l = y + x, r = y - x;
  float m = max(1.0f, max(fabsf(l), fabsf(r)));
  setTarget(l / m * g_set.max_speed, r / m * g_set.max_speed);
}

void tank(float l, float r) {
  setTarget(expo(clamp1(l)) * g_set.max_speed, expo(clamp1(r)) * g_set.max_speed);
}

void keepAlive() {
  portENTER_CRITICAL(&mux);
  lastCmdMs = millis();
  portEXIT_CRITICAL(&mux);
}

void stop() {
  portENTER_CRITICAL(&mux);
  target[0] = target[1] = 0;
  haveCmd = false;
  testCh = -1;
  calUntil = 0;
  portEXIT_CRITICAL(&mux);
}

void calMode() {
  portENTER_CRITICAL(&mux);
  calUntil = millis() + CAL_TIMEOUT_MS;  // a running test still wins
  lastCmdMs = millis();
  portEXIT_CRITICAL(&mux);
}

void test(int ch, float v, uint32_t ms) {
  if (ch < 0 || ch > 1) return;
  portENTER_CRITICAL(&mux);
  testCh = ch;
  testV = clamp1(v);
  testUntil = millis() + min<uint32_t>(ms, 3000);
  calUntil = 0;
  lastCmdMs = millis();
  haveCmd = true;
  portEXIT_CRITICAL(&mux);
}

static int pulseFor(int i, float v) {
  const DriveServoCfg &c = g_set.drive[i];
  if (c.reverse) v = -v;
  if (fabsf(v) < 0.005f) return c.center_us;
  float mag = c.deadband_us + fabsf(v) * (c.span_us - c.deadband_us);
  return c.center_us + (int)lroundf(v > 0 ? mag : -mag);
}

void update(uint32_t now, bool allowed) {
  float dt = (now - lastUpdate) / 1000.0f;
  lastUpdate = now;

  float tgt[2];
  bool fs, cal, tst;
  int tch;
  float tv;
  portENTER_CRITICAL(&mux);
  // Signed: a command handled after the loop read `now` is stamped later than it.
  fs = !haveCmd || (int32_t)(now - lastCmdMs) > (int32_t)FAILSAFE_MS;
  cal = calUntil && (int32_t)(calUntil - now) > 0;
  if (!cal) calUntil = 0;
  tst = testCh >= 0 && (int32_t)(testUntil - now) > 0;
  if (!tst) testCh = -1;
  tch = testCh;
  tv = testV;
  tgt[0] = target[0];
  tgt[1] = target[1];
  if (fs) {
    target[0] = target[1] = 0;
    haveCmd = false;
  }
  portEXIT_CRITICAL(&mux);

  if (fs || !allowed || cal) tgt[0] = tgt[1] = 0;

  st.failsafe = fs;
  st.cal = cal;
  st.test = tst && allowed && !fs;

  if (st.test) {
    // Raw test: bypasses ramp and speed limit, applies trim/reverse.
    for (int i = 0; i < 2; i++) {
      cur[i] = (i == tch) ? tv : 0;
      int us = pulseFor(i, cur[i]);
      servos[i].writeUs(us);
      st.out[i] = cur[i];
      st.us[i] = us;
    }
    stoppedSince = 0;
    return;
  }

  float step = g_set.accel > 0 ? g_set.accel * dt : 2.0f;
  for (int i = 0; i < 2; i++) {
    float t = tgt[i];
    if (t * cur[i] < 0) cur[i] = 0;              // reversing: stop first
    if (fabsf(t) <= fabsf(cur[i])) cur[i] = t;   // slowing down: immediate
    else cur[i] += constrain(t - cur[i], -step, step);
  }

  bool stopped = cur[0] == 0 && cur[1] == 0;
  if (!stopped) stoppedSince = 0;
  else if (!stoppedSince) stoppedSince = now ? now : 1;
  bool pulsesOff = g_set.idle_off && !cal && stopped && now - stoppedSince > 300;

  for (int i = 0; i < 2; i++) {
    if (pulsesOff) {
      servos[i].off();
    } else {
      servos[i].writeUs(cal ? g_set.drive[i].center_us : pulseFor(i, cur[i]));
    }
    st.out[i] = cur[i];
    st.us[i] = servos[i].us();
  }
}

Status status() { return st; }

}  // namespace drive
