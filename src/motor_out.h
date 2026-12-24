// One brushed motor on half a TB6612FNG, driven through IN1/IN2 with that
// channel's PWM pin tied high. "On" = one input high, other low; "off" part of
// each PWM cycle = both high (brake), which gives smooth low-speed control.
// Uses one LEDC channel per motor: it is moved to whichever input is chopped.
#pragma once
#include "config.h"

class MotorOut {
 public:
  MotorOut(int in1, int in2, int ledcChannel) : in_{in1, in2}, ch_(ledcChannel) {}

  void begin() {
    for (int p : in_) {
      pinMode(p, OUTPUT);
      digitalWrite(p, HIGH);  // both high = brake
    }
#if ESP_ARDUINO_VERSION_MAJOR < 3
    ledcSetup(ch_, MOTOR_PWM_HZ, MOTOR_RES_BITS);
#endif
  }

  // -1..1 of the voltage at VM. 0 = brake.
  void write(float v) {
    v = constrain(v, -1.0f, 1.0f);
    int chop = v > 0 ? 1 : (v < 0 ? 0 : -1);  // input that carries the PWM
    if (chop != chop_) {
      if (chop_ >= 0) detach(in_[chop_]);
      if (chop >= 0) attach(in_[chop]);
      chop_ = chop;
    }
    if (chop >= 0) {
      const uint32_t top = 1UL << MOTOR_RES_BITS;
      duty(in_[chop], top - (uint32_t)lroundf(fabsf(v) * top));  // high = brake
    }
  }

 private:
  void attach(int pin) {
    const uint32_t top = 1UL << MOTOR_RES_BITS;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttachChannel(pin, MOTOR_PWM_HZ, MOTOR_RES_BITS, ch_);
    duty(pin, top);
#else
    duty(pin, top);  // start braked, then connect the pin
    ledcAttachPin(pin, ch_);
#endif
  }
  void detach(int pin) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcDetach(pin);
#else
    ledcDetachPin(pin);
#endif
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  void duty(int pin, uint32_t d) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(pin, d);
#else
    (void)pin;
    ledcWrite(ch_, d);
#endif
  }

  int in_[2], ch_;
  int chop_ = -1;
};
