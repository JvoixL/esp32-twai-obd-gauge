#pragma once

#include <Arduino.h>

#include "display_profile.hpp"

class Backlight {
 public:
  void begin();
  void setBrightness(uint8_t value);
  uint8_t level() const {
    return level_;
  }

 private:
  void pulse(uint8_t count);
  uint8_t level_ = 0;  // 0=off; AW9364 levels 1=max ... 16=min.
};
