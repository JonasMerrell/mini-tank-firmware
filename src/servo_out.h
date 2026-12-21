// One 50 Hz servo output on an LEDC channel, in microseconds.
// Used for both continuous drive servos and (later) positional arm servos.
#pragma once
#include "config.h"

class ServoOut {
 public:
  ServoOut(int pin, int ledcChannel) : pin_(pin), ch_(ledcChannel) {}

  // Start PWM and immediately output `us` (normally the stop/centre pulse).
  void begin(int us) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttachChannel(pin_, SERVO_HZ, SERVO_RES_BITS, ch_);
#else
    ledcSetup(ch_, SERVO_HZ, SERVO_RES_BITS);
    ledcAttachPin(pin_, ch_);
#endif
    writeUs(us);
  }

  void writeUs(int us) {
    us = constrain(us, PULSE_MIN_US, PULSE_MAX_US);
    us_ = us;
    write(dutyFor(us));
  }

  // No pulses at all (pin held low). A servo with no signal stops / goes limp.
  void off() {
    us_ = 0;
    write(0);
  }

  int us() const { return us_; }

 private:
  static uint32_t dutyFor(int us) {
    const uint32_t period = 1000000UL / SERVO_HZ;
    return (uint32_t)((uint64_t)us * ((1UL << SERVO_RES_BITS) - 1) / period);
  }
  void write(uint32_t duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(pin_, duty);
#else
    ledcWrite(ch_, duty);
#endif
  }

  int pin_, ch_;
  int us_ = 0;
};
