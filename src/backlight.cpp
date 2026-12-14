#include "backlight.hpp"

#include "board_pins.hpp"
#include "brightness_control.hpp"

void Backlight::begin() {
  pinMode(board::kBacklightEnable, OUTPUT);
  digitalWrite(board::kBacklightEnable, LOW);
  delayMicroseconds(3000);
}

void Backlight::setBrightness(uint8_t value) {
  if (value == 0) {
    if (level_ != 0) {
      digitalWrite(board::kBacklightEnable, LOW);
      delayMicroseconds(3000);
      level_ = 0;
    }
    return;
  }

  // AW9364: level 1 is 20mA/channel and level 16 is 1.25mA/channel.
  const uint8_t target = aw9364StableLevel(value, level_);

  if (level_ == 0) {
    digitalWrite(board::kBacklightEnable, HIGH);  // First rising edge = level 1.
    delayMicroseconds(25);
    level_ = 1;
  }

  if (target != level_) {
    const uint8_t count = static_cast<uint8_t>((target - level_ + 16) % 16);
    pulse(count);
    level_ = target;
  }
}

void Backlight::pulse(uint8_t count) {
  // Keep every low period safely below the AW9364 500us shutdown window.
  noInterrupts();
  for (uint8_t i = 0; i < count; ++i) {
    digitalWrite(board::kBacklightEnable, LOW);
    delayMicroseconds(2);
    digitalWrite(board::kBacklightEnable, HIGH);
    delayMicroseconds(2);
  }
  interrupts();
}
