#include "drive.h"
#include "config.h"
#include "motor_out.h"
#include "settings.h"

namespace drive {

static MotorOut motors[2] = {MotorOut(PIN_L_IN1, PIN_L_IN2, LEDC_CH_DRIVE_L),
                             MotorOut(PIN_R_IN1, PIN_R_IN2, LEDC_CH_DRIVE_R)};

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
// Shared with input tasks (guarded by mux).
static float target[2] = {0, 0};
static uint32_t lastCmdMs = 0;
static bool haveCmd = false;
static int testCh = -1;
static float testV = 0;
static uint32_t testUntil = 0;
// Loop-only state.
static float cur[2] = {0, 0};
static uint32_t lastUpdate = 0;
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
  pinMode(PIN_STBY, OUTPUT);
  digitalWrite(PIN_STBY, LOW);
  for (auto &m : motors) m.begin();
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
  portEXIT_CRITICAL(&mux);
}

void test(int ch, float v, uint32_t ms) {
  if (ch < 0 || ch > 1) return;
  portENTER_CRITICAL(&mux);
  testCh = ch;
  testV = clamp1(v);
  testUntil = millis() + min<uint32_t>(ms, 3000);
  lastCmdMs = millis();
  haveCmd = true;
  portEXIT_CRITICAL(&mux);
}

// Track command -> signed fraction of the pack voltage.
static float dutyFor(int i, float v, float packV) {
  const DriveMotorCfg &c = g_set.drive[i];
  if (fabsf(v) < 0.005f) return 0;
  float lo = c.min_pct / 100.0f;
  float mag = (lo + fabsf(v) * (1.0f - lo)) * c.power_pct / 100.0f;
  if (packV < BATT_NOPACK_V) packV = BATT_FULL_V;  // no reading: assume a full pack
  mag *= min(1.0f, MOTOR_MAX_V / packV);
  return (v > 0) != c.reverse ? mag : -mag;
}

void update(uint32_t now, bool allowed, float packV) {
  float dt = (now - lastUpdate) / 1000.0f;
  lastUpdate = now;

  float tgt[2];
  bool fs, tst;
  int tch;
  float tv;
  portENTER_CRITICAL(&mux);
  // Signed: a command handled after the loop read `now` is stamped later than it.
  fs = !haveCmd || (int32_t)(now - lastCmdMs) > (int32_t)FAILSAFE_MS;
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

  if (fs || !allowed) tgt[0] = tgt[1] = 0;

  st.failsafe = fs;
  st.test = tst && allowed && !fs;

  if (st.test) {
    // Raw test: bypasses ramp and speed limit, applies reverse.
    for (int i = 0; i < 2; i++) cur[i] = (i == tch) ? tv : 0;
  } else {
    float step = g_set.accel > 0 ? g_set.accel * dt : 2.0f;
    for (int i = 0; i < 2; i++) {
      float t = tgt[i];
      if (t * cur[i] < 0) cur[i] = 0;              // reversing: stop first
      if (fabsf(t) <= fabsf(cur[i])) cur[i] = t;   // slowing down: immediate
      else cur[i] += constrain(t - cur[i], -step, step);
    }
  }

  for (int i = 0; i < 2; i++) {
    float d = dutyFor(i, cur[i], packV);
    motors[i].write(d);
    st.out[i] = cur[i];
    st.pct[i] = (int)lroundf(d * 100);
  }
  // Driver asleep whenever the tank must not move.
  digitalWrite(PIN_STBY, !fs && allowed ? HIGH : LOW);
}

Status status() { return st; }

}  // namespace drive
