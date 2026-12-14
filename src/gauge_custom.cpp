#include "gauge_ui.hpp"
#include "ui_fonts.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace {
// Cache geometric coverage once per layout; subsequent frames only color pixels.
struct RingPixel {int8_t x,y;uint16_t angle;uint8_t alpha;};
void ringRange(GaugeCanvas& s,int cx,int cy,int radius,float first,float last,uint16_t color){
  first=constrain(first,0.f,1.f);last=constrain(last,0.f,1.f);
  if(last<first)std::swap(first,last);if(last-first<.0001f)return;
  static int cachedRadius=-1;static std::vector<RingPixel> mask;
  if(cachedRadius!=radius){
    mask.clear();const int extent=radius+4;
    for(int y=-extent;y<=extent;++y)for(int x=-extent;x<=extent;++x){
      float coverage=constrain(4.f-std::fabs(std::sqrt(float(x*x+y*y))-radius),0.f,1.f);
      if(coverage<=0)continue;
      float angle=std::atan2(float(y),float(x))*57.295779513f-135.f;
      if(angle<0)angle+=360.f;if(angle>270.f)continue;
      mask.push_back({int8_t(x),int8_t(y),uint16_t(angle*100),uint8_t(coverage*255)});
    }
    cachedRadius=radius;
  }
  // The three-cell page normally uses one theme color.  Reusing its complete
  // alpha palette avoids 256 RGB conversions for every ring on every frame.
  static uint16_t shadeColor=0,shades[256];static bool shadesReady=false;
  if(!shadesReady||shadeColor!=color){shadesReady=true;shadeColor=color;const int r=((color>>11)&31)*255/31,g=((color>>5)&63)*255/63,b=(color&31)*255/31;
    for(int a=0;a<256;++a)shades[a]=lgfx::swap565(r*a/255,g*a/255,b*a/255);}
  auto* pixels=static_cast<uint16_t*>(s.getBuffer());const int stride=s.width();
  const int begin=int(27000*first),end=int(27000*last);
  for(const auto& p:mask)if(p.angle>=begin&&p.angle<=end)pixels[(cy+p.y)*stride+cx+p.x]=shades[p.alpha];
  for(float angle:{135.f+270.f*first,135.f+270.f*last}){
    const float x=cx+radius*std::cos(angle*.01745329252f),y=cy+radius*std::sin(angle*.01745329252f);
    s.smoothSegment(x,y,x+.001f,y,3.5f,color);
  }
}
void ring(GaugeCanvas& s,int cx,int cy,int radius,float fraction,uint16_t color){ringRange(s,cx,cy,radius,0,fraction,color);}
void ringMarker(GaugeCanvas& s,int cx,int cy,int radius,float fraction,uint16_t color){
  ringRange(s,cx,cy,radius,fraction-.009f,fraction+.009f,color);
}
void bipolarBar(GaugeCanvas& s,int x,int y,int w,int h,float value,float minimum,float maximum,uint16_t color){
  const int center=x+w/2,half=w/2;int fill=0;
  if(value<0&&minimum<0)fill=std::lround(constrain(value/minimum,0.f,1.f)*half);
  else if(value>0&&maximum>0)fill=std::lround(constrain(value/maximum,0.f,1.f)*(w-half));
  if(fill>0){if(value<0)s.fillRect(center-fill,y,fill,h,color);else s.fillRect(center,y,fill,h,color);}
  const int marker=std::max(5,std::min(8,h/3));
  s.fillRect(center-marker/2,y,marker,h,color);
}
void fillBarFromLeft(GaugeCanvas& s,int x,int y,int w,int h,int fill,int radius,uint16_t color,uint16_t background){
  fill=std::max(0,std::min(w,fill));if(!fill)return;
  if(fill==w){s.fillRoundRect(x,y,w,h,radius,color);return;}
  s.fillRoundRect(x,y,std::min(w,fill+radius),h,radius,color);
  s.fillRect(x+fill,y,std::min(radius,w-fill),h,background);
}
const lgfx::IFont* numberFont(lgfx::LGFX_Sprite& s,const String& text,const String* alternate,
                              int maxWidth,int maxHeight,int radius){
  const lgfx::IFont* candidates[]={&ui_fonts::custom120,&ui_fonts::custom96,&ui_fonts::custom80,&ui_fonts::custom64,&ui_fonts::number,&ui_fonts::tire,&ui_fonts::medium,&ui_fonts::label,&ui_fonts::small};
  for(auto* font:candidates){
    s.setFont(font);const int height=s.fontHeight();
    int width=maxWidth;
    if(radius){const float dy=height*.5f+8;const float inside=radius-8;
      width=dy<inside?std::min(width,int(2*std::sqrt(inside*inside-dy*dy))):0;}
    if(height<=maxHeight&&s.textWidth(text)<=width&&
       (!alternate||s.textWidth(*alternate)<=width))return font;
  }
  s.setFont(&ui_fonts::small);return &ui_fonts::small;
}
void icon(GaugeCanvas& s,int x,int y,int id){
  const uint16_t color=0xBDF7;
  auto line=[&](float a,float b,float c,float d){s.smoothSegment(x+a,y+b,x+c,y+d,.8f,color);};
  if(id==0||id==1||id==7||id==9||id==11||(id>=17&&id<=20)){
    s.drawRoundRect(x+5,y,5,13,2,color);s.fillSmoothCircle(x+7,y+14,3,color);
    line(7,5,7,13);for(int i=0;i<3;++i)line(13,3+i*4,17,3+i*4);
  }else if(id==3||id==22){
    line(1,5,5,5);line(5,5,8,2);line(8,2,15,2);line(15,2,18,6);
    line(18,6,21,6);line(21,6,21,14);line(21,14,16,14);line(16,14,13,17);
    line(13,17,5,17);line(5,17,5,13);line(5,13,1,13);line(1,13,1,5);line(9,0,14,0);
  }else if(id==5||id==6||id==2){
    s.drawRoundRect(x,y+3,20,13,2,color);line(4,0,7,0);line(13,0,16,0);
    line(4,9,8,9);line(6,7,6,11);line(13,9,17,9);
  }else if(id>=13&&id<=16){
    s.drawRoundRect(x+3,y,15,18,5,color);s.drawRoundRect(x+7,y+3,7,12,2,color);
  }else{
    for(int i=0;i<12;++i){float a=(180+i*15)*.01745329252f,b=(195+i*15)*.01745329252f;
      line(10+9*cosf(a),13+9*sinf(a),10+9*cosf(b),13+9*sinf(b));}
    line(10,13,15,5);line(1,16,19,16);
  }
}
const char* title(int id){
  static const char* names[]={"COOLANT","OIL TEMP","GEN LOAD","RPM","SPEED","BATTERY","CURRENT","BAT TEMP","ABS BOOST","INTAKE","HUMIDITY","WINDOW","CAN LOAD","LF PRESS","RF PRESS","LR PRESS","RR PRESS","LF TEMP","RF TEMP","LR TEMP","RR TEMP","BOOST","TORQUE"};
  return names[id];
}
}

void GaugeUi::drawCustom(){
  if(style_==2){drawPixelGrid(model_.config.custom_metrics,model_.config.custom_cells,true);return;}
  auto& s=canvas_;const auto& c=model_.config;const int count=constrain(int(c.custom_cells),2,4);
  const int w=s.width(),h=s.height();const uint32_t now=millis();
  const bool twoRows=count==4&&!c.custom_style;
  for(int i=0;i<count;++i){
    const int left=twoRows?(i%2)*w/2:i*w/count;
    const int right=twoRows?left+w/2:(i+1)*w/count;
    const int top=twoRows?(i/2)*h/2:0,bottom=twoRows?top+h/2:h;
    const int cw=right-left,cx=(left+right)/2;
    const uint8_t id=c.custom_metrics[i];if(id>=kMetricCount)continue;
    const auto& spec=kMetrics[id];const auto live=model_.value(id);
    const bool valid=live.fresh(now,spec.fresh_ms)&&std::isfinite(live.value);
    const bool alarm=model_.alarm(id);const bool critical=alarm&&spec.severity>=2;
    const uint16_t color=alarm?(critical&&((now/125)&1)?0x7800:TFT_RED):c.bar_color;
    const float minimum=model_.customMinimum(i),maximum=model_.customMaximum(i);
    const float display=custom_bars_[i].update(id,live.value,valid,now);
    const float fraction=valid?constrain((display-minimum)/(maximum-minimum),0.f,1.f):0.f;
    const String text=valid?String(id==21&&std::fabs(live.value)<=0.02f?0.f:live.value,unsigned(spec.decimals)):"--";
    if(draw_static_){
    if(twoRows){if(i==1)s.drawFastVLine(w/2,5,h-10,0x3186);
      if(i==2)s.drawFastHLine(5,h/2,w-10,0x3186);}
    else if(i)s.drawFastVLine(left,8,h-16,0x3186);
    s.setTextDatum(lgfx::textdatum_t::top_left);s.setTextColor(TFT_WHITE);
    s.setFont(&ui_fonts::label);if(s.textWidth(title(id))>cw-43)s.setFont(&ui_fonts::caption);
    s.drawString(title(id),left+9,top+(twoRows?5:12));icon(s,right-30,top+(twoRows?5:12),id);
    }
    int numberWidth=cw-16,numberY=h*43/100,unitY=h-72,maxHeight=h-105,ringRadius=0;
    if(c.custom_style){
      const int radius=std::min((h-64)/2,(cw-14)/2),cy=h/2+2;
      if(draw_static_)ring(s,cx,cy,radius,1.f,0x18C3);
      if(!static_only_&&valid){
        if(id==6){
          const float magnitude=display<0&&minimum<0?constrain(display/minimum,0.f,1.f):
                                display>0&&maximum>0?constrain(display/maximum,0.f,1.f):0.f;
          if(display<0)ringRange(s,cx,cy,radius,.5f*(1.f-magnitude),.5f,color);
          else if(display>0)ringRange(s,cx,cy,radius,.5f,.5f+.5f*magnitude,color);
          ringMarker(s,cx,cy,radius,.5f,color);
        }else ring(s,cx,cy,radius,fraction,color);
      }
      numberWidth=2*(radius-8);numberY=cy-8;unitY=cy+radius*0.65f;maxHeight=radius;ringRadius=radius;
    }else{
      // Keep the value and the bar as separate rows in two, three and four
      // cells. The former full-height fill hid most of the numerical display.
      const int bx=left+9,by=twoRows?bottom-29:h-42,bw=cw-18,bh=twoRows?22:20;
      numberWidth=bw-8;numberY=twoRows?top+55:91;
      unitY=twoRows?numberY+2:147;maxHeight=twoRows?42:97;
      if(twoRows){s.setFont(&ui_fonts::medium);
        const String unit=String(spec.unit)=="C"?"°C":spec.unit;
        numberWidth=std::max(30,bw-18-s.textWidth(unit));}
      if(draw_static_)s.fillRoundRect(bx,by,bw,bh,4,0x18C3);
      const int fill=std::lround(fraction*bw);
      if(!static_only_&&valid){if(id==6)bipolarBar(s,bx,by,bw,bh,display,minimum,maximum,color);
        else if(fill>0)fillBarFromLeft(s,bx,by,bw,bh,fill,std::min(4,fill/2),color,0x18C3);}
    }
    if(!static_only_){const String* prior=rolling_numbers_[i].initialized?&rolling_numbers_[i].text:nullptr;
      const auto* font=numberFont(s,text,prior,numberWidth,maxHeight,ringRadius);
      const int clipTop=c.custom_style?numberY-maxHeight/2:numberY-maxHeight/2;
      if(twoRows){
        s.setFont(font);const int valueWidth=std::max(s.textWidth(text),prior?s.textWidth(*prior):0);
        const String unit=String(spec.unit)=="C"?"°C":spec.unit;
        s.setFont(&ui_fonts::medium);const int unitWidth=s.textWidth(unit);
        const int start=cx-(valueWidth+8+unitWidth)/2;
        drawRollingText(i,text,start+valueWidth/2,numberY,font,!valid?0xBDF7:TFT_WHITE,
                        start-2,clipTop,valueWidth+4,maxHeight,lgfx::textdatum_t::middle_center);
        s.setFont(&ui_fonts::medium);s.setTextDatum(lgfx::textdatum_t::middle_left);
        s.setTextColor(0xBDF7);s.drawString(unit,start+valueWidth+8,unitY);
      }else drawRollingText(i,text,cx,numberY,font,!valid?0xBDF7:TFT_WHITE,
                            left+3,clipTop,cw-6,maxHeight,lgfx::textdatum_t::middle_center);}
    if(draw_static_){s.setTextDatum(lgfx::textdatum_t::middle_center);
    s.setFont(&ui_fonts::medium);s.setTextColor(0xBDF7);
    if(!twoRows)s.drawString(String(spec.unit)=="C"?"°C":spec.unit,cx,unitY);
    if(c.custom_style){s.setFont(&ui_fonts::caption);s.setTextDatum(lgfx::textdatum_t::top_left);
    s.drawString(String(minimum,c.custom_range_enabled[i]?spec.decimals:0),left+13,h-30);
    s.setTextDatum(lgfx::textdatum_t::top_right);s.drawString(String(maximum,c.custom_range_enabled[i]?spec.decimals:0),right-13,h-30);}
    }
  }
}
