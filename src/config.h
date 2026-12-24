// Mini Tank: compile-time hardware configuration.
// Everything a user might want to change at run time (trim, speed, Wi-Fi)
// lives in settings.h and is stored in NVS instead.
#pragma once
#include <Arduino.h>

#define FW_VERSION "2.2.0"

// Two boards, picked by the chip being built for (platformio.ini):
//   env c3      ESP32-C3 Super Mini,       ../perfboard/layout.py
//   env devkit  ESP32 DevKit V1 (30 pins), ../perfboard/layout_devkit.py
// test/host/check_pins.py compares the pins below with those two layouts.

// The perfboards have no battery divider, so there is no low-battery warning or
// cutoff and the 6 V motor cap assumes a full pack. Set to 1 only if PIN_BATT is
// wired: pack+ -> 100k -> PIN_BATT -> 33k -> GND, 100 nF across the 33k.
#ifndef HAS_BATT_SENSE
#define HAS_BATT_SENSE 0
#endif
// Excavator arm (SG90 positional servos). Its pins are not driven unless
// ENABLE_ARM is 1. See arm.h / arm.cpp.
#ifndef ENABLE_ARM
#define ENABLE_ARM 0
#endif

// ---- pins --------------------------------------------------------------------
// TB6612FNG motor driver, PWMA and PWMB tied to 3.3 V. L/R = the track, which is
// not the same driver channel on both boards. IN1 high = that motor's + is OUT1.
#if CONFIG_IDF_TARGET_ESP32
// ESP32 DevKit V1. Channel A = right, B = left. None of these are strapping pins,
// and all of them float at reset: the driver's own pull-downs hold them low.
#define BOARD_NAME "ESP32 DevKit V1"
constexpr int PIN_L_IN1   = 22;  // BIN1
constexpr int PIN_L_IN2   = 23;  // BIN2
constexpr int PIN_R_IN1   = 19;  // AIN1
constexpr int PIN_R_IN2   = 18;  // AIN2
constexpr int PIN_STBY    = 21;
constexpr int PIN_BATT    = 34;  // ADC1_CH6 (ADC2 doesn't work with Wi-Fi on), not wired
constexpr int PIN_LED     = 2;   // onboard blue LED on most of these boards, not checked on ours
constexpr bool LED_ACTIVE_LOW = false;
constexpr int PIN_ARM_SWING  = 26;
constexpr int PIN_ARM_BOOM   = 25;
constexpr int PIN_ARM_STICK  = 32;
constexpr int PIN_ARM_BUCKET = 33;
#else
// ESP32-C3 Super Mini. Channel A = left, B = right. GPIO6/20/21 are high for a
// moment at power-up, so STBY must be on GPIO3 (floats at reset, the driver pulls
// it low): the motors stay off until the firmware runs.
#define BOARD_NAME "ESP32-C3 Super Mini"
constexpr int PIN_L_IN1   = 5;   // AIN1
constexpr int PIN_L_IN2   = 6;   // AIN2
constexpr int PIN_R_IN1   = 21;  // BIN1
constexpr int PIN_R_IN2   = 20;  // BIN2
constexpr int PIN_STBY    = 3;
constexpr int PIN_BATT    = 4;   // ADC1_CH4, not wired
constexpr int PIN_LED     = 8;   // onboard blue LED
constexpr bool LED_ACTIVE_LOW = true;
constexpr int PIN_ARM_SWING  = 7;
constexpr int PIN_ARM_BOOM   = 10;
constexpr int PIN_ARM_STICK  = 0;
constexpr int PIN_ARM_BUCKET = 1;
#endif

// ---- drive motors (N20, 6 V, on a 2S pack) -------------------------------------
constexpr int   MOTOR_PWM_HZ   = 20000;  // above hearing
constexpr int   MOTOR_RES_BITS = 10;
constexpr float MOTOR_MAX_V    = 6.0f;   // average motor voltage at full speed

// ---- arm servo PWM ---------------------------------------------------------------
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
