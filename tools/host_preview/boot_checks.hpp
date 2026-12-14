#pragma once
#include "boot_animation.hpp"
inline void checkBootPainter(){
  assert(boot_animation::kSecondMs==1700);
  int prior=-1;for(uint32_t t=3800;t<=4400;t+=10){auto f=boot_animation::sample(t,336);assert(!f.first&&f.reveal>=prior&&f.reveal<=336);prior=f.reveal;}
  assert(prior==336);
  lgfx::LGFX_Sprite canvas;canvas.setColorDepth(16);assert(canvas.createSprite(336,132));
  boot_animation::Painter painter;
  assert(painter.render(canvas,2500));
  bool first_visible=false;for(int y=0;y<132&&!first_visible;++y)for(int x=0;x<336;++x)first_visible|=canvas.readPixel(x,y)!=TFT_BLACK;
  assert(first_visible);
  assert(painter.render(canvas,4800));
  bool second_visible=false;for(int y=0;y<132&&!second_visible;++y)for(int x=0;x<336;++x)second_visible|=canvas.readPixel(x,y)!=TFT_BLACK;
  assert(second_visible);
  assert(!painter.render(canvas,5500));painter.release();
  printf("Boot timeline / monotonic reveal / code-drawn branding checks passed\n");
}
