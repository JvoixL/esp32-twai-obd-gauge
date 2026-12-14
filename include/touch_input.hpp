#pragma once

#include <Arduino.h>

#include "display_profile.hpp"

#include <TouchDrvCSTXXX.hpp>

enum class TouchGesture : uint8_t {
  kNone, kTap, kSwipeLeft, kSwipeRight, kDragVertical, kDragEnd,
  kBack, kRecover
};

struct TouchEvent {
  TouchGesture gesture = TouchGesture::kNone;
  int16_t x = 0;
  int16_t y = 0;
  int16_t delta_y = 0;
};

class TouchInput {
 public:
  bool begin();
  TouchEvent poll();
  void setEnabled(bool enabled) { enabled_ = enabled; }
  void setFlip(bool flip){flip_=flip;}
  void setRequireLongBack(bool enabled){require_long_back_=enabled;}
  bool enabled() const { return enabled_; }

 private:
  TouchDrvCSTXXX driver_;
  static void homeCallback(void* user_data);
  bool home_seen_=false,home_latched_=false,home_long_sent_=false;
  uint32_t home_report_at_=0,home_started_at_=0;
  bool enabled_ = true,require_long_back_=false;
  bool pressed_ = false, flip_=false, hold_sent_=false, online_=false;
  bool vertical_drag_=false;
  uint32_t last_poll_=0;
  int16_t start_x_ = 0;
  int16_t start_y_ = 0;
  int16_t last_x_ = 0;
  int16_t last_y_ = 0;
  int16_t reported_y_ = 0;
  uint32_t started_at_ = 0;
};
