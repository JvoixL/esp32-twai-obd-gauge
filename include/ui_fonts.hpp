#pragma once
#include <LovyanGFX.hpp>

// Native-size, 8-bit coverage glyphs. Shared by firmware and host previews.
namespace ui_fonts {
struct Glyph { uint32_t code, offset; uint16_t width, height, advance; int16_t x, y; };
class Font : public lgfx::IFont {
 public:
  Font(const Glyph* glyphs, const uint8_t* alpha, uint16_t count, uint16_t height, uint16_t baseline)
      : glyphs_(glyphs), alpha_(alpha), count_(count), height_(height), baseline_(baseline) {}
  void getDefaultMetric(lgfx::FontMetrics* m) const override;
  bool updateFontMetric(lgfx::FontMetrics* m, uint16_t code) const override;
  bool inkBounds(const char* text, int& top, int& bottom) const;
  int height() const { return height_; }
  size_t drawChar(lgfx::LGFXBase* gfx, int32_t x, int32_t y, uint16_t code,
                 const lgfx::TextStyle* style, lgfx::FontMetrics* metrics, int32_t& filled_x) const override;
 private:
  const Glyph* find(uint16_t code) const;
  const Glyph* glyphs_;
  const uint8_t* alpha_;
  uint16_t count_, height_, baseline_;
};
extern const Font small, label, medium, number, tire, gear, clock, chinese, caption;
extern const Font custom120, custom96, custom80, custom64;
extern const Font v1_mode, v1_mode_small;
}
