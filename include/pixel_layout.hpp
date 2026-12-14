#pragma once

namespace pixel_gauge {
struct Rect {int x,y,w,h;};
struct Cell {Rect label,value,bar;int stretch,gap;bool centered;};
struct Layout {Cell cells[4];Rect lines[2];};
// Balanced native 480x222 grids. Every cell follows the same visual order:
// label, right-aligned value with baseline-aligned unit, then a 10px bar.
inline Layout layout(int count,int width,int height){
  Layout p{};
  auto cell=[](int x,int y,int w){return Cell{{x+12,y+12,w-24,w==480?21:14},
    {x+12,y+(w==480?34:43),w-24,w==480?56:42},{x+12,y+97,w-24,10},100,1,false};};
  if(count==2){p.cells[0]=cell(0,0,480);p.cells[1]=cell(0,111,480);p.lines[0]={0,110,480,1};}
  else if(count==3){p.cells[0]=cell(0,0,480);p.cells[1]=cell(0,111,240);p.cells[2]=cell(240,111,240);
    p.lines[0]={0,110,480,1};p.lines[1]={240,111,1,111};}
  else {for(int i=0;i<4;++i)p.cells[i]=cell(i%2*240,i/2*111,240);
    p.lines[0]={240,1,1,221};p.lines[1]={0,110,480,1};}
  auto scale=[&](Rect& r){r={r.x*width/480,r.y*height/222,r.w*width/480,r.h*height/222};};
  for(auto& c:p.cells){scale(c.label);scale(c.value);scale(c.bar);}
  for(auto& r:p.lines)scale(r);
  return p;
}
} // namespace pixel_gauge
