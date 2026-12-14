#pragma once

#include <Arduino.h>

#include "display_profile.hpp"

namespace board {

// Custom 480x222 board with an 8-bit parallel ST7796 panel.
constexpr int kBacklightEnable = 42;  // Module pad 35, AW9364 1-wire EN input.
constexpr int kDisplayD0 = 8;
constexpr int kDisplayD1 = 14;
constexpr int kDisplayD2 = 18;
constexpr int kDisplayD3 = 17;
constexpr int kDisplayD4 = 16;
constexpr int kDisplayD5 = 15;
constexpr int kDisplayD6 = 11;
constexpr int kDisplayD7 = 12;
constexpr int kDisplayWrite = 48;
constexpr int kDisplayCs = 10;
constexpr int kDisplayDc = 9;
constexpr int kDisplayReset = 47;
constexpr int kDisplayTe = 7;  // Reserved for tear-effect synchronization.
constexpr int kTouchSda = 5;
constexpr int kTouchScl = 6;
constexpr int kTouchReset = 13;
constexpr int kTouchIrq = 21;
constexpr uint8_t kTouchAddress = 0x5A;
constexpr int kEncoderA = 39;
constexpr int kEncoderB = 40;
constexpr int kEncoderButton = 41;
constexpr int kBuzzer = 4;

constexpr int kCanTx = 1;
constexpr int kCanRx = 2;

}  // namespace board
