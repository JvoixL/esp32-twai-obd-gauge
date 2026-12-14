#pragma once
#include <LovyanGFX.hpp>
#include "motion_fonts.hpp"

namespace aa_text {
inline uint32_t next(const char*& p){uint8_t c=*p++;if(c<128)return c;if((c&0xE0)==0xC0){uint32_t n=(c&31)<<6;n|=uint8_t(*p++)&63;return n;}if((c&0xF0)==0xE0){uint32_t n=(c&15)<<12;n|=(uint8_t(*p++)&63)<<6;n|=uint8_t(*p++)&63;return n;}return '?';}
inline const motion_fonts::Glyph* find(const motion_fonts::Font& f,uint32_t c){for(int i=0;i<f.count;++i)if(f.glyphs[i].code==c)return f.glyphs+i;return nullptr;}
inline int width(const motion_fonts::Font& f,const String& text){int w=0;const char* p=text.c_str();while(*p){auto g=find(f,next(p));if(g)w+=g->advance;}return w;}
struct CachedGlyph {const motion_fonts::Glyph* glyph=nullptr;uint16_t fg=0,bg=0;lgfx::rgb565_t* pixels=nullptr;};
inline lgfx::rgb565_t* cached(const motion_fonts::Font& f,const motion_fonts::Glyph* g,uint16_t fg,uint16_t bg){
  static CachedGlyph entries[96];static size_t used=0,bytes=0;
  for(size_t i=0;i<used;++i)if(entries[i].glyph==g&&entries[i].fg==fg&&entries[i].bg==bg)return entries[i].pixels;
  const size_t size=g->width*g->height*sizeof(lgfx::rgb565_t);if(used==96||bytes+size>49152)return nullptr;
  auto* pixels=static_cast<lgfx::rgb565_t*>(malloc(size));if(!pixels)return nullptr;
  const int fr=((fg>>11)&31)*255/31,fc=((fg>>5)&63)*255/63,fb=(fg&31)*255/31;
  const int br=((bg>>11)&31)*255/31,bc=((bg>>5)&63)*255/63,bb=(bg&31)*255/31;
  for(int i=0;i<g->width*g->height;++i){const int a=pgm_read_byte(f.alpha+g->offset+i);pixels[i].raw=lgfx::color565(br+(fr-br)*a/255,bc+(fc-bc)*a/255,bb+(fb-bb)*a/255);}
  auto& entry=entries[used++];entry.glyph=g;entry.fg=fg;entry.bg=bg;entry.pixels=pixels;bytes+=size;return pixels;
}
inline void draw(lgfx::LGFX_Sprite& s,const motion_fonts::Font& f,const String& text,int x,int y,uint16_t fg=0xFFFF,uint16_t bg=0x1082,int align=0){
  if(align)x-=width(f,text)/(align==1?2:1);
  const int fr=((fg>>11)&31)*255/31,fgc=((fg>>5)&63)*255/63,fb=(fg&31)*255/31;
  const int br=((bg>>11)&31)*255/31,bgc=((bg>>5)&63)*255/63,bb=(bg&31)*255/31;
  const char* p=text.c_str();while(*p){const auto* g=find(f,next(p));if(!g)continue;
    if(auto* pixels=cached(f,g,fg,bg)){s.pushImage(x+g->x,y+g->y,g->width,g->height,pixels);x+=g->advance;continue;}
    for(int yy=0;yy<g->height;++yy)for(int xx=0;xx<g->width;++xx){const uint8_t a=pgm_read_byte(f.alpha+g->offset+yy*g->width+xx);if(a)s.drawPixel(x+g->x+xx,y+g->y+yy,s.color565(br+(fr-br)*a/255,bgc+(fgc-bgc)*a/255,bb+(fb-bb)*a/255));}
    x+=g->advance;
  }
}
}
