// Mini Tank: compile-time hardware configuration.
// Everything a user might want to change at run time (trim, speed, Wi-Fi)
// lives in settings.h and is stored in NVS instead.
#pragma once
#include <Arduino.h>

#define FW_VERSION "1.1.0-servo"
#define FW_MARKER "@minitank:c3-servo;"  // Wi-Fi updates only accept files with the same marker

// ---- pins (ESP32-C3 Super Mini) --------------------------------------------
constexpr int PIN_DRIVE_L = 5;
constexpr int PIN_DRIVE_R = 6;
// Jonas's servo tank has no battery divider: GPIO4 floats, so it must not be read. Set to 1 only if
// it's wired (pack+ -> 100k -> GPIO4 -> 33k -> GND). Without it: no low-battery warning or cutoff.
#ifndef HAS_BATT_SENSE
#define HAS_BATT_SENSE 0
#endif
constexpr int PIN_BATT    = 4;   // ADC1_CH4, pack+ -> 100k -> GPIO4 -> 33k -> GND
constexpr int PIN_LED     = 8;   // onboard blue LED
constexpr bool LED_ACTIVE_LOW = true;

// Reserved for the excavator arm (SG90 positional servos). Not driven unless
// ENABLE_ARM is 1. See arm.h / arm.cpp.
#ifndef ENABLE_ARM
#define ENABLE_ARM 0
#endif
constexpr int PIN_ARM_SWING  = 7;
constexpr int PIN_ARM_BOOM   = 10;
constexpr int PIN_ARM_STICK  = 0;
constexpr int PIN_ARM_BUCKET = 1;

// ---- servo PWM ---------------------------------------------------------------
// The C3 has 6 LEDC channels: 2 drive + 4 arm uses all of them.
constexpr int SERVO_HZ        = 50;
constexpr int SERVO_RES_BITS  = 14;   // 20 ms / 16384 = 1.22 us per step
constexpr int LEDC_CH_DRIVE_L = 0;
constexpr int LEDC_CH_DRIVE_R = 1;
constexpr int LEDC_CH_ARM0    = 2;    // arm joints use 2..5
constexpr int PULSE_MIN_US    = 500;  // hard clamp on anything we output
constexpr int PULSE_MAX_US    = 2500;

// ---- battery -----------------------------------------------------------------
constexpr float BATT_DIVIDER   = (100.0f + 33.0f) / 33.0f;  // pack V per ADC V
constexpr float BATT_NOPACK_V  = 3.0f;   // below this: no pack (running from USB)
constexpr float BATT_FULL_V    = 8.4f;
constexpr uint32_t BATT_TRIP_MS = 2000;  // must stay below a threshold this long

// ---- timing ------------------------------------------------------------------
constexpr uint32_t FAILSAFE_MS     = 300;  // no control message -> stop
constexpr uint32_t CONTROL_HZ      = 100;  // drive loop rate
constexpr uint32_t STATUS_MS       = 200;  // status push to the phone
constexpr uint32_t CAL_TIMEOUT_MS  = 1000; // trim mode ends if the page stops asking

// ---- Wi-Fi -------------------------------------------------------------------
// Default AP: "MiniTank-XXXX" (last 2 MAC bytes), password below, page at
// http://192.168.4.1 . The password and an optional home network can be
// changed from the page (stored in NVS).
constexpr const char *AP_SSID_PREFIX   = "MiniTank-";
constexpr const char *AP_DEFAULT_PASS  = "minitank";   // >= 8 chars
constexpr const char *MDNS_NAME        = "minitank";   // http://minitank.local
constexpr uint32_t STA_CONNECT_MS      = 12000;        // then fall back to AP
// Many C3 Super Minis have a poor antenna match and drop out at full power;
// 8.5 dBm is the usual fix and plenty for driving within ~20 m.
#define WIFI_TX_POWER WIFI_POWER_8_5dBm
