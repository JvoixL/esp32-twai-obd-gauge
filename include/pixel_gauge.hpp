#pragma once
#include <Arduino.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "pixel_reference_font.hpp"
#include "monogram_font.hpp"

// Small fixed state per visible cell; no animation queues or glyph allocations.
namespace pixel_gauge {
constexpr uint32_t kTrailMs=100;
struct NumberState {
  String text,old;
  uint32_t sample=0,started=0;
  int id=-1;
  bool valid=false,rolling=false;
  void update(int metric,const String& next,bool fresh,uint32_t stamp,uint32_t now){
    id=metric;text=old=next;sample=stamp;started=now;valid=fresh;rolling=false;
  }
};
struct RpmState {
  int target=0,lit=0,segments=0,stepSize=1;
  uint32_t stepAt=0,trailAt=0;
  float last=0;
  bool valid=false,trail=false;
  void update(float value,bool fresh,int count,float minimum,float maximum,uint32_t now){
    const int next=fresh?int(std::lround(constrain((value-minimum)/(maximum-minimum),0.f,1.f)*count)):0;
    // Match the newest sample immediately, on both rising and falling edges.
    lit=target=next;segments=count;last=value;valid=fresh;trail=false;stepAt=now;
  }
};
inline uint16_t dim(uint16_t c,int n,int d){
  return ((((c>>11)&31)*n/d)<<11)|((((c>>5)&63)*n/d)<<5)|((c&31)*n/d);
}
// Reference silhouettes, scaled with hard integer pixel boundaries (no blur).
inline const Glyph& digit(char c){
  for(const auto& g:referenceDigits)if(g.code==c)return g;
  return referenceDigits[10];
}
inline const LabelGlyph* letter(char c){
  if(c>='a'&&c<='z')c-=32;
  for(const auto& g:referenceLabels)if(g.code==c)return &g;
  return nullptr;
}
inline int width(const String& text,int height=32,int gap=3){
  return monoWidth(text.c_str(),height);
}
inline int labelWidth(const char* text,int height){
  return monoWidth(text,height);
}
template<class Canvas> void glyph(Canvas& s,const Glyph& g,int x,int y,int height,uint16_t color,int clipTop,int clipBottom,int xHeight=0){
  if(!xHeight)xHeight=height;
  // Merge identical raster rows and consecutive filled pixels into rectangles.
  for(int row=0;row<32;){
    int end=row+1;while(end<32&&g.rows[end]==g.rows[row])++end;
    const int top=std::max(clipTop,y+(row*height+16)/32),bottom=std::min(clipBottom,y+(end*height+16)/32);
    if(bottom>top)for(int col=0;col<g.width;){
      if(!(g.rows[row]&(1u<<(g.width-col-1)))){++col;continue;}
      int right=col+1;while(right<g.width&&(g.rows[row]&(1u<<(g.width-right-1))))++right;
      int x0=x+(col*xHeight+16)/32,x1=x+(right*xHeight+16)/32;
      if(x1>x0)s.fillRect(x0,top,x1-x0,bottom-top,color);col=right;
    }
    row=end;
  }
}
template<class Canvas> void number(Canvas& s,const NumberState& state,int x,int y,int height,uint16_t color,uint32_t now,int gap=3,int xHeight=0){
  monoText(s,state.text.c_str(),x,y,height,color);
}
template<class Canvas> void label(Canvas& s,const char* text,int x,int y,int height,uint16_t color){
  monoText(s,text,x,y,height,color);
}
} // namespace pixel_gauge
