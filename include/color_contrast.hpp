#pragma once

#include <stdint.h>

// Pick a readable foreground for text drawn directly on an RGB565 fill.
// The integer luminance threshold keeps pale greens, yellows, cyan and white
// on dark text while retaining white text on the normal dark gauge palette.
inline bool lightRgb565(uint16_t color) {
  const uint16_t red=((color>>11)&0x1F)*255/31;
  const uint16_t green=((color>>5)&0x3F)*255/63;
  const uint16_t blue=(color&0x1F)*255/31;
  return red*299UL+green*587UL+blue*114UL>=150000UL;
}

inline uint16_t textOnRgb565(uint16_t background,
                             uint16_t light=0xFFFF,
                             uint16_t dark=0x0000) {
  return lightRgb565(background)?dark:light;
}
