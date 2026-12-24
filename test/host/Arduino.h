// Minimal Arduino stub for host tests of drive.cpp.
#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <string>
using String = std::string;
using std::min; using std::max;
#define ESP_ARDUINO_VERSION_MAJOR 2
inline uint32_t g_millis = 0;
inline uint32_t millis() { return g_millis; }
inline uint32_t g_duty[8];
inline void ledcSetup(int, int, int) {}

inline void ledcWrite(int ch, uint32_t d) { g_duty[ch] = d; }
template <class T, class A, class B> T constrain(T v, A lo, B hi) { return v < lo ? lo : (v > hi ? hi : v); }
#define HIGH 1
#define LOW 0
#define OUTPUT 1
inline int g_pin[32], g_att[32];   // level; attached LEDC channel + 1
inline void pinMode(int, int) {}
inline void digitalWrite(int p, int v) { g_pin[p] = v; }
inline void ledcAttachPin(int p, int ch) { g_att[p] = ch + 1; }
inline void ledcDetachPin(int p) { g_att[p] = 0; }
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) (void)(x)
#define portEXIT_CRITICAL(x) (void)(x)
