#pragma once

#include <stdint.h>
#include "vehicle_data.hpp"

// The vehicle's 58xd value is a dimmer command, not an ambient-light sensor.
// Keep the last valid command through short UDS gaps instead of jumping to the
// manual fallback, which is often much brighter than the night setting.
class AutoBrightness {
 public:
  uint8_t target(bool enabled, uint8_t manual, uint8_t minimum,
                 uint8_t maximum, const LiveValue& source) {
    if (!enabled) {
      seen_ = false;
      sample_at_ = UINT32_MAX;
      return manual;
    }
    if (source.valid && source.updated_at != sample_at_) {
      filtered_pct_ = seen_ ? filtered_pct_ + 0.35f * (source.value - filtered_pct_)
                            : source.value;
      sample_at_ = source.updated_at;
      seen_ = true;
    }
    if (!seen_) return manual;
    float fraction = (filtered_pct_ - 39.895f) / 60.105f;
    if (fraction < 0.f) fraction = 0.f;
    if (fraction > 1.f) fraction = 1.f;
    return static_cast<uint8_t>(minimum + fraction * (maximum - minimum));
  }

  bool usingVehicle() const { return seen_; }
  float filteredPercent() const { return filtered_pct_; }

 private:
  uint32_t sample_at_ = UINT32_MAX;
  float filtered_pct_ = 0.f;
  bool seen_ = false;
};

// AW9364 has 16 discrete current levels. A few digital brightness counts of
// hysteresis stop one-step chatter near a quantization boundary.
inline uint8_t aw9364Level(uint8_t value) {
  return 16 - static_cast<uint8_t>((static_cast<uint16_t>(value) * 15 + 127) / 255);
}

inline uint8_t aw9364StableLevel(uint8_t value, uint8_t current) {
  const uint8_t requested = aw9364Level(value);
  if (current < 1 || current > 16 || requested == current) return requested;
  const int center = (16 - current) * 17;
  if (requested < current && int(value) < center + 12) return current;
  if (requested > current && int(value) > center - 12) return current;
  return requested;
}
