#pragma once
#include <LovyanGFX.hpp>
#include "display_profile.hpp"
#include <algorithm>

namespace boot_animation {
constexpr uint32_t kFirstMs=3800,kSecondMs=1700,kTotalMs=kFirstMs+kSecondMs;
inline float ease(float v){v=constrain(v,0.f,1.f);return v*v*(3-2*v);}
struct Frame {bool first;float intensity;int reveal;};
inline Frame sample(uint32_t elapsed,int width){
  Frame f={elapsed<kFirstMs,1.f,width};
  if(f.first)f.intensity=elapsed<2900?ease(elapsed/2900.f):elapsed<3250?1:1-ease((elapsed-3250)/550.f);
  else {const uint32_t t=elapsed-kFirstMs;f.reveal=std::min(width,int(ease(t/600.f)*width));f.intensity=t<600?.55f:t<850?.55f+.45f*ease((t-600)/250.f):t<1350?1:1-ease((t-1350)/350.f);}
  return f;
}
class Painter {
 public:
  void release(){}
  bool render(lgfx::LGFX_Sprite& canvas,uint32_t elapsed){
    if(elapsed>=kTotalMs)return false;
    const bool first=elapsed<kFirstMs;
    const int width=first?(profile::kLargeDisplay?132:96):(profile::kLargeDisplay?336:224);
    const auto frame=sample(elapsed,width);
    const uint8_t level=uint8_t(constrain(int(frame.intensity*255.f+0.5f),0,255));
    const uint16_t color=first?lgfx::color565(level,level,level):
      lgfx::color565(uint8_t(level*22/255),uint8_t(level*131/255),level);
    canvas.fillScreen(TFT_BLACK);
    canvas.setTextDatum(lgfx::textdatum_t::middle_center);
    canvas.setTextColor(color);
    canvas.setTextSize(first?(profile::kLargeDisplay?4:3):(profile::kLargeDisplay?3:2));
    canvas.drawString(first?"TWAI":"OBD GAUGE",canvas.width()/2,canvas.height()/2);
    if(!first&&frame.reveal<width){
      const int left=(canvas.width()-width)/2+frame.reveal;
      canvas.fillRect(left,0,canvas.width()-left,canvas.height(),TFT_BLACK);
    }
    return true;
  }
};
}
