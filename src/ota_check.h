// Checks an uploaded firmware file while it streams in. No Arduino code, so it can be host-tested.
// The file must be an app image (not the merged USB file or a bootloader) and must contain this
// build's marker, so a motor-driver build can't end up on the servo tank or the other way round.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

class OtaCheck {
 public:
  explicit OtaCheck(const char *marker) : marker_(marker) {}
  void reset() { *this = OtaCheck(marker_); }

  void feed(const uint8_t *d, size_t n) {
    for (size_t i = 0; i < n; i++) {
      if (pos_ < sizeof head_) head_[pos_] = d[i];
      pos_++;
      // The marker starts with a character it doesn't repeat, so this simple match is enough.
      if (!found_) {
        if (d[i] == (uint8_t)marker_[hit_]) hit_++;
        else hit_ = d[i] == (uint8_t)marker_[0] ? 1 : 0;
        if (!marker_[hit_]) found_ = true;
      }
    }
  }
  bool headReady() const { return pos_ >= sizeof head_; }
  // 0xE9 = ESP image; the app descriptor's magic word follows the image and segment headers.
  bool isApp() const {
    static const uint8_t desc[4] = {0x32, 0x54, 0xCD, 0xAB};
    return headReady() && head_[0] == 0xE9 && !memcmp(head_ + 32, desc, 4);
  }
  bool rightTank() const { return found_; }

 private:
  const char *marker_;
  uint8_t head_[36] = {};
  size_t pos_ = 0, hit_ = 0;
  bool found_ = false;
};
