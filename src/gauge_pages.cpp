#include "gauge_ui.hpp"
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdlib>
#include <utility>
#include "aa_text.hpp"
#include "color_contrast.hpp"
#include "ui_fonts.hpp"

void GaugeUi::drawLampTest(){
  auto& s=canvas_;const int w=s.width(),h=s.height();
  const uint8_t group=current_page_-kLampTestPage;
  const char* titles[]={"REAR FOG  094F","REVERSE 0951  PARAM 00",
                        "FRONT FOG 0950  PARAM 02"};
  s.setTextDatum(lgfx::textdatum_t::middle_center);s.setFont(&ui_fonts::label);s.setTextColor(TFT_WHITE);
  s.drawString(titles[group],w/2,18);
  const auto& timing=data_.lamp_timing[group];const auto& state=data_.lamp_test[group];
  const bool active=data_.lamp_test_mask&(1u<<group);const uint16_t total=timing.on_ms+timing.return_ms;
  const String values[]={String(1000.0f/total,1)+" Hz",String(timing.on_ms)+" ms",String(timing.return_ms)+" ms"};
  const char* labels[]={"TARGET","ON HOLD","RETURN HOLD"};
  for(int i=0;i<3;++i){
    const int left=i*w/3+3,cx=(2*i+1)*w/6,width=w/3-6;
    const bool selected=lamp_control_mode_&&lamp_selection_==i;
    const bool editing=selected&&lamp_editing_;const uint16_t background=editing?model_.config.bar_color:TFT_BLACK;
    if(editing)s.fillRoundRect(left,40,width,62,6,background);
    const uint16_t border=selected?model_.config.bar_color:0x7BEF;
    for(int inset=0;inset<(selected?3:1);++inset)s.drawRoundRect(left+inset,40+inset,width-2*inset,62-2*inset,std::max(3,6-inset),border);
    const uint16_t text=editing?textOnRgb565(background):TFT_WHITE;
    s.setFont(&ui_fonts::small);s.setTextColor(editing?text:0xBDF7);s.drawString(labels[i],cx,52);
    s.setTextColor(text);s.drawString(values[i],cx,76);s.setTextColor(editing?text:0x7BEF);s.drawString("-",left+12,76);s.drawString("+",left+width-12,76);
  }
  const bool start_selected=lamp_control_mode_&&lamp_selection_==3;
  // Follow acknowledged ON/RETURN phases, so the card flashes with the
  // commanded lamp rather than an independent display timer.
  const bool lit=active&&state.commanded_on;
  const uint16_t lamp_border=group==0?0xF800:0xA69F;
  const uint16_t start_background=lit?(group==0?0x5800:0x3A94):TFT_BLACK;
  if(lit)s.fillRoundRect(3,108,w-6,78,8,start_background);
  const uint16_t start_border=start_selected||active?lamp_border:0x7BEF;
  for(int inset=0;inset<(start_selected?3:1);++inset)s.drawRoundRect(3+inset,108+inset,w-6-2*inset,78-2*inset,std::max(4,8-inset),start_border);
  const uint16_t start_text=lit?textOnRgb565(start_background):TFT_WHITE;s.setFont(&ui_fonts::label);s.setTextColor(start_text);
  s.drawString(active?"STOP / RETURN ECU":"START TEST",w/2,128);s.setFont(&ui_fonts::small);s.setTextColor(start_text);s.drawString(state.status,w/2,151);
  if(state.effective_hz_x100)s.drawString(String("ACT ")+String(state.effective_hz_x100/100.0f,2)+" Hz  PERIOD "+String(state.actual_period_ms)+" ms",w/2,171);
  else s.drawString(String("ACK ON ")+String(state.on_latency_ms)+" / RETURN "+String(state.return_latency_ms)+" ms",w/2,171);
  s.setTextColor(state.nrc?TFT_RED:0xBDF7);s.drawString(state.nrc?String("NRC ")+String(state.nrc,HEX):
      (model_.config.data_source!=0?String("Select WIRED CAN to test"):
       lamp_control_mode_?(lamp_editing_?String("Rotate adjust | press OK | hold exit"):String("Rotate select | press enter | hold exit")):
       String("Press encoder to control | cycles ")+String(state.cycles)),w/2,h-14);
}

void GaugeUi::drawLampCurrent(){
  auto& s=canvas_;const int w=s.width();const uint32_t now=millis();
  const auto& current=data_.lamp_current;
  const bool valid=current.valid&&uint32_t(now-current.updated_at)<=2500;
  s.setTextDatum(lgfx::textdatum_t::middle_center);
  s.setFont(&ui_fonts::label);s.setTextColor(TFT_WHITE);
  s.drawString("LED CURRENT  199D  mA",w/2,17);

  // Confirmed channel mapping for this vehicle, arranged front to rear.
  // Turn indicators are omitted. Plate and rear fog share one center position.
  struct LampCell {uint8_t row,col,channel;const char* label;uint16_t color;};
  constexpr uint16_t brake=0xF800,normal=0xBDF7;
  static const LampCell cells[]={
    {0,0,12,"L FRONT FOG",normal}, {0,2,13,"R FRONT FOG",normal},
    {1,0,28,"L REVERSE",normal}, {1,2,29,"R REVERSE",normal},
    {2,0,20,"L BRAKE",brake}, {2,1,22,"HIGH BRAKE",brake}, {2,2,21,"R BRAKE",brake}
  };
  auto drawCell=[&](int x,int y,int width,uint8_t channel,const char* label,uint16_t color,bool half){
    // Dim RGB565 fills mimic translucency against the black page background.
    // A small nonzero reading may be leakage/noise; only a powered lamp fills.
    if(valid&&current.channels_ma[channel]>10)
      s.fillRoundRect(x+1,y+1,width-2,52,2,color==brake?0x5800:0x39E7);
    s.drawRoundRect(x,y,width,54,3,color);
    s.setFont(&ui_fonts::caption);s.setTextColor(color);
    s.drawString(label,x+width/2,y+17);
    s.setTextColor(TFT_WHITE);
    const String reading=valid?String(current.channels_ma[channel])+(half?"mA":" mA"):"--";
    s.drawString(reading,x+width/2,y+39);
  };
  for(const auto& cell:cells){
    drawCell(4+cell.col*w/3,30+cell.row*59,w/3-8,cell.channel,cell.label,cell.color,false);
  }
  const int middle=4+w/3,half=(w/3-12)/2;
  drawCell(middle,89,half,25,"PLATE",normal,true);
  drawCell(middle+half+4,89,half,26,"REAR FOG",brake,true);
  s.drawRoundRect(middle,30,w/3-8,54,3,valid?0x7BEF:TFT_RED);
  s.setFont(&ui_fonts::caption);s.setTextColor(0xBDF7);
  s.drawString(valid?"199D  LIVE":"199D  WAIT",middle+(w/3-8)/2,47);
  s.setTextColor(valid?0x7BEF:TFT_RED);
  s.drawString(String("SET  ")+model_.lamp_current_hz+" Hz",middle+(w/3-8)/2,69);
}

void GaugeUi::drawPaddleTest(){
  auto& s=canvas_;const int w=s.width();const uint32_t now=millis();
  const auto& paddle=data_.paddle;
  const bool valid=paddle.valid&&uint32_t(now-paddle.updated_at)<=500;
  const bool down=valid&&paddle.down,up=valid&&paddle.up;
  s.setTextDatum(lgfx::textdatum_t::middle_center);
  s.setFont(&ui_fonts::label);s.setTextColor(TFT_WHITE);
  s.drawString("TIPTRONIC  1F07",w/2,18);

  auto card=[&](int x,const char* direction,const char* action,bool active,
                uint16_t active_fill,uint16_t active_border,uint8_t bit){
    constexpr int y=39,height=158;const int width=w/2-11;
    const uint16_t fill=active?active_fill:TFT_BLACK;
    const uint16_t border=active?active_border:0x7BEF;
    s.fillRoundRect(x,y,width,height,10,fill);
    s.drawRoundRect(x,y,width,height,10,border);
    s.drawRoundRect(x+1,y+1,width-2,height-2,9,border);
    const uint16_t text=active?textOnRgb565(fill):TFT_WHITE;
    s.setFont(&ui_fonts::label);s.setTextColor(text);
    s.drawString(direction,x+width/2,66);
    s.setFont(&ui_fonts::small);s.setTextColor(active?text:0xBDF7);
    s.drawString(action,x+width/2,99);
    s.setFont(&ui_fonts::label);s.setTextColor(text);
    s.drawString(!valid?"NO DATA":active?"PRESSED":"READY",x+width/2,133);
    s.setFont(&ui_fonts::caption);s.setTextColor(active?text:0x7BEF);
    const bool bit_set=valid&&(paddle.raw&(1u<<bit));
    const String bit_value=valid?String("BIT ")+String(bit)+" = "+String(bit_set?1:0):String("BIT ")+String(bit)+" = --";
    s.drawString(bit_value,x+width/2,174);
  };
  card(6,"-  DOWN","LEFT PADDLE",down,0x7800,TFT_RED,0);
  card(w/2+5,"UP  +","RIGHT PADDLE",up,0x001F,model_.config.bar_color,1);
  s.setFont(&ui_fonts::caption);s.setTextColor(valid?0x7BEF:TFT_RED);
  const String raw=String(paddle.raw<16?"0":"")+String(paddle.raw,HEX);
  s.drawString(valid?String("RAW ")+raw+"   CNT "+String(paddle.counter)+"   MFL "+String(paddle.mfl_trigger):String("WAITING FOR 1F07"),w/2,213);
}

void GaugeUi::drawTrend(){
  auto& s=canvas_;const int w=s.width(),h=s.height();const auto& c=model_.config;const auto& m=model_.trendSpec(c.trend_metric);
  s.setFont(&ui_fonts::label);s.setTextDatum(lgfx::textdatum_t::top_left);s.setTextColor(TFT_WHITE);if(draw_static_)s.drawString(String("TREND  ")+m.name,10,6);
  if(!static_only_){const auto live=model_.trendValue(c.trend_metric);s.setTextDatum(lgfx::textdatum_t::top_right);s.drawString(live.fresh(millis(),m.fresh_ms)?String(live.value,unsigned(m.decimals))+" "+m.unit:"--",w-10,6);}
  s.setFont(&ui_fonts::small);
  const int l=60,r=w-12,t=34,b=h-30;const uint32_t window=model_.window(),now=millis();const float minimum=model_.trendMinimum(),maximum=model_.trendMaximum();
  auto y=[&](float v){return b-int((constrain(v,minimum,maximum)-minimum)*(b-t)/(maximum-minimum));};
  if(draw_static_){for(int i=0;i<=8;++i)s.drawFastVLine(l+(r-l)*i/8,t,b-t,0x3186);
  for(int i=0;i<=4;++i){const int yy=t+(b-t)*i/4;s.drawFastHLine(l,yy,r-l,0x3186);s.setTextDatum(lgfx::textdatum_t::middle_right);s.setTextColor(0xBDF7);s.drawString(String(maximum-(maximum-minimum)*i/4,m.decimals>0?1:0),l-4,yy);}
  if(c.alarm_lines&&c.trend_metric<kMetricCount&&c.alarms[c.trend_metric].enabled){if(m.low_limit)s.drawFastHLine(l,y(c.alarms[c.trend_metric].low),r-l,TFT_RED);if(m.high_limit)s.drawFastHLine(l,y(c.alarms[c.trend_metric].high),r-l,TFT_RED);}
  }
  if(static_only_)return;
  // Aggregate each screen column into min/max envelopes. Invalid samples break segments.
  static float lo[480],hi[480],last[480];static bool valid[480],gap[480];memset(valid,0,sizeof(valid));memset(gap,0,sizeof(gap));
  for(int i=0;i<w;++i){lo[i]=FLT_MAX;hi[i]=-FLT_MAX;last[i]=0;}
  for(size_t i=0;i<model_.sampleCount();++i){const auto& p=model_.sample(i);const uint32_t age=now-p.at;if(age>window)continue;const int x=l+(uint64_t(window-age)*(r-l))/window;if(x<l||x>r)continue;if(!p.valid){gap[x]=true;continue;}lo[x]=std::min(lo[x],p.value);hi[x]=std::max(hi[x],p.value);last[x]=p.value;valid[x]=true;}
  const uint16_t colors[]={0,0x0000,0xF800,0xFD20,0xFFE0,0x07E0,0x07FF,0x001F,0xF81F};const uint16_t color=c.trend_color_index?colors[c.trend_color_index]:c.bar_color;const float width=float(c.trend_line_width+1);
  int px=-1,py=0;for(int x=l;x<=r;++x){if(gap[x])px=-1;if(!valid[x])continue;const int yy=y(last[x]);s.drawWideLine(x,y(hi[x]),x,y(lo[x]),width,color);
    if(px>=0){if(c.smoothing){const int span=x-px;int prev=py;for(int n=1;n<=span;++n){float u=float(n)/span;float ease=c.smoothing==2?u*u*u*(10+u*(-15+6*u)):u*u*(3-2*u);int ny=py+(yy-py)*ease;s.drawWideLine(px+n-1,prev,px+n,ny,width,color);prev=ny;}}else s.drawWideLine(px,py,x,yy,width,color);}px=gap[x]?-1:x;py=yy;
  }
  s.setTextDatum(lgfx::textdatum_t::top_left);s.setTextColor(0xBDF7);s.drawString(String(kTimeDivSeconds[c.time_div])+" s/div  |  "+model_.interval()+" ms  |  "+model_.sampleCount()+" pts",l,h-22);
}

void GaugeUi::drawMotion(){
  auto& s=canvas_;const int w=s.width(),h=s.height(),split=w*61/100;const uint32_t now=millis();
  constexpr uint16_t panel=0x0841,card=0x10A3,grid=0x2945,gridBright=0x4A69,muted=0xBDF7;
  const bool valid=data_.imu_valid&&!data_.imu_interference&&now-data_.imu_updated_at<250;
  if(draw_static_){
    s.fillRoundRect(3,3,split-5,h-6,10,panel);s.drawRoundRect(3,3,split-5,h-6,10,grid);
    s.fillRoundRect(split+2,3,w-split-5,h-6,10,panel);s.drawRoundRect(split+2,3,w-split-5,h-6,10,grid);
  }
  const auto& label=profile::kLargeDisplay?motion_fonts::label:motion_fonts::small;
  const auto& number=profile::kLargeDisplay?motion_fonts::value:motion_fonts::angle;
  if(draw_static_)aa_text::draw(s,label,"G-FORCE",13,9);
  const float magnitude=hypotf(data_.longitudinal_g,data_.lateral_g);
  if(valid&&(magnitude>=motion_peak_g_||!motion_peak_at_||now-motion_peak_at_>2000)){motion_peak_g_=magnitude;motion_peak_at_=now;}
  if(!static_only_)aa_text::draw(s,number,valid?String(magnitude,2)+" G":"-- G",split-13,4,TFT_WHITE,panel,2);
  if(draw_static_)aa_text::draw(s,label,"ATTITUDE",split+11,9);
  if(valid&&(!motion_display_hz_at_||now-motion_display_hz_at_>=1000)){motion_display_hz_=uint16_t(data_.imu_hz+.5f);motion_display_hz_at_=now;}

  const int header=profile::kLargeDisplay?39:34;
  const int cx=split/2,cy=128;
  const int r=profile::kLargeDisplay?78:std::min((h-8-header)/2,split/2-28);
  const int ball=profile::kLargeDisplay?12:9,travel=r-ball-3;
  const float range=0.5f*(1<<model_.config.g_range);
  if(draw_static_){
    s.fillSmoothCircle(cx,cy,r+3,grid);s.fillSmoothCircle(cx,cy,r+1,model_.config.bar_color);s.fillSmoothCircle(cx,cy,r-1,panel);
    s.drawCircle(cx,cy,r*2/3,grid);s.drawCircle(cx,cy,r/3,grid);s.drawLine(cx-r+4,cy,cx+r-4,cy,gridBright);s.drawLine(cx,cy-r+4,cx,cy+r-4,gridBright);
    aa_text::draw(s,motion_fonts::small,String(range*.5f,1)+"G",12,h-25,muted,panel);
  }
  if(static_only_)return;
  auto forcePoint=[&](float lateral,float longitudinal){
    lateral=constrain(lateral,-range,range);longitudinal=constrain(longitudinal,-range,range);
    return std::pair<float,float>{cx-lateral/range*travel,cy-longitudinal/range*travel};
  };
  if(valid){
    bool have_previous=false;float previous_x=0,previous_y=0;uint32_t previous_at=0;
    for(int i=0;i<VehicleData::kMotionTrailCount;++i){const auto& p=data_.motion_trail[(data_.motion_trail_head+i)%VehicleData::kMotionTrailCount];const uint32_t age=now-p.at;
      if(!p.at||age>2300){have_previous=false;continue;}
      const auto point=forcePoint(p.lateral_mg/1000.f,p.longitudinal_mg/1000.f);
      if(have_previous&&p.at>=previous_at){
        const uint8_t strength=uint8_t(35+(2300-age)*220/2300);
        const uint16_t color=s.color565(8*strength/255,155*strength/255,255*strength/255);
        s.drawWideLine(previous_x,previous_y,point.first,point.second,age<650?2.6f:age<1500?2.0f:1.35f,color);
      }
      previous_x=point.first;previous_y=point.second;previous_at=p.at;have_previous=true;
    }
    const auto current=forcePoint(data_.lateral_g,data_.longitudinal_g);const int bx=current.first,by=current.second;
    const uint16_t forceColor=magnitude>range*.85f?0xF800:magnitude>range*.60f?0xFFE0:model_.config.bar_color;
    s.fillSmoothCircle(bx,by,ball,forceColor);
  }
  aa_text::draw(s,motion_fonts::small,valid?String("PEAK ")+String(motion_peak_g_,2):"PEAK --",12,31,muted,panel);
  aa_text::draw(s,motion_fonts::small,valid?String("Z ")+(data_.vertical_g>=0?"+":"")+String(data_.vertical_g,2):"Z --",split-12,31,muted,panel,2);
  const bool braking=data_.brake_light_updated_at&&now-data_.brake_light_updated_at<1500&&data_.brake_light_on;
  s.fillSmoothCircle(split-25,h-23,9,braking?TFT_RED:0x1800);s.drawCircle(split-25,h-23,9,braking?0xFBAE:0x4000);

  auto signedAngle=[&](float v){return String(v>=0?"+":"")+String(v,1)+"°";};
  String status=!data_.imu_online?"离线":!model_.config.imu_enabled?"关闭":data_.imu_interference?"声音干扰":!data_.imu_calibrated?"待校准":valid?String(motion_display_hz_)+" Hz":"过期";
  aa_text::draw(s,motion_fonts::status,status,w-12,11,muted,panel,2);
  aa_text::draw(s,motion_fonts::small,valid?String("P ")+signedAngle(data_.pitch):"P --",split+11,30,muted,panel);
  aa_text::draw(s,motion_fonts::small,valid?String("R ")+signedAngle(data_.roll):"R --",w-12,30,muted,panel,2);

  const int hc=split+(w-split)/2,hy=122;
  const int hr=std::min((w-split)/2-10,profile::kLargeDisplay?80:43);
  if(valid){const float angle=data_.roll*0.01745329252f,cs=cosf(angle),sn=sinf(angle),offset=constrain(data_.pitch,-30.f,30.f)*hr/30;
    for(int yy=-hr;yy<=hr;++yy){const int dx=sqrtf(hr*hr-yy*yy);s.drawFastHLine(hc-dx,hy+yy,2*dx+1,0x2124);
      if(fabsf(sn)<0.0001f){if(yy*cs+offset<0)s.drawFastHLine(hc-dx,hy+yy,2*dx+1,0x249F);}
      else {const int boundary=floorf((-yy*cs-offset)/sn);if(sn>0){const int end=std::min(dx,boundary);if(end>=-dx)s.drawFastHLine(hc-dx,hy+yy,end+dx+1,0x249F);}else{const int start=std::max(-dx,boundary+1);if(start<=dx)s.drawFastHLine(hc+start,hy+yy,dx-start+1,0x249F);}}
    }
    const float a=constrain(offset,-float(hr),float(hr)),half=sqrtf(std::max(0.f,float(hr*hr)-a*a));
    s.drawWideLine(hc-half*cs-a*sn,hy+half*sn-a*cs,hc+half*cs-a*sn,hy-half*sn-a*cs,1.5f,TFT_WHITE);
    for(int step=-8;step<=8;++step){if(!step)continue;const float pitch=step*2.5f,q=(pitch-data_.pitch)*hr/30.f;if(fabsf(q)>hr-8)continue;
      const bool ten=step%4==0,five=step%2==0;const int wanted=ten?22:five?13:6;const int available=std::max(3,int(sqrtf(std::max(0.f,float(hr*hr)-q*q)))-5);const int len=std::min(wanted,available);
      const float px=hc+q*sn,py=hy+q*cs;s.drawWideLine(px-len*cs,py+len*sn,px+len*cs,py-len*sn,ten?1.45f:1.f,ten?TFT_WHITE:muted);
      if(ten&&fabsf(q)<hr-22){const String value=String(abs(step)*5/2);s.setFont(&ui_fonts::caption);s.setTextColor(TFT_WHITE);s.setTextDatum(lgfx::textdatum_t::middle_center);const int gap=len+10;s.drawString(value,px-gap*cs,py+gap*sn);s.drawString(value,px+gap*cs,py-gap*sn);}
    }
  }else s.fillSmoothCircle(hc,hy,hr,card);
  s.drawCircle(hc,hy,hr+2,grid);s.drawCircle(hc,hy,hr+1,model_.config.bar_color);s.drawCircle(hc,hy,hr,TFT_WHITE);
  auto referenceWing=[&](bool right,uint16_t color,float width){const int direction=right?1:-1;
    s.drawWideLine(hc+direction*40,hy,hc+direction*17,hy,width,color);
    s.drawWideLine(hc+direction*17,hy,hc+direction*17,hy+9,width,color);
  };
  referenceWing(false,TFT_BLACK,5.f);referenceWing(true,TFT_BLACK,5.f);s.fillCircle(hc,hy,5,TFT_BLACK);
  referenceWing(false,TFT_YELLOW,2.f);referenceWing(true,TFT_YELLOW,2.f);s.fillCircle(hc,hy,3,TFT_YELLOW);
}

void GaugeUi::refreshRecorder(){
  history_valid_=recorder_.readHistory(history_back_,history_record_,&history_pedal_);
  if(recorder_tab_==1)recorder_.reviewEvent(event_slot_);
  if(recorder_tab_==3&&history_valid_)recorder_.reviewTrip(history_record_.session);
}
void GaugeUi::drawRecorder(){
  auto& s=canvas_;const int w=s.width(),h=s.height();s.setFont(&ui_fonts::chinese);s.setTextDatum(lgfx::textdatum_t::middle_center);
  const char* tabs[]={"当前行程","事件","历史采样","历史行程"};if(draw_static_)for(int i=0;i<4;++i){const uint16_t tab=i==recorder_tab_?model_.config.bar_color:0x18C3;s.fillRoundRect(i*w/4+3,3,w/4-6,30,4,tab);s.setTextColor(textOnRgb565(tab));s.drawString(tabs[i],(2*i+1)*w/8,18);}
  if(static_only_)return;
  s.setTextDatum(lgfx::textdatum_t::top_left);
  auto line=[&](int y,const String& text){s.setTextColor(TFT_WHITE);s.drawString(text,12,y);};
  if(recorder_tab_==0||recorder_tab_==3){const auto& t=recorder_tab_==0?recorder_.trip():recorder_.historicalTrip();
    line(42,String("行程 #")+t.session+"   "+t.seconds+" s   时间 --");
    auto v=[&](int flag,float f,int decimals){return t.valid_flags&(1<<flag)?String(f,decimals):String("--");};
    line(70,"最高车速 "+v(0,t.max_speed,0)+" km/h    转速 "+v(1,t.max_rpm,0));
    line(98,"最高水温 "+v(2,t.max_coolant,0)+" C    油温 "+v(3,t.max_oil,1)+" C");
    line(126,"峰值增压 "+v(4,t.max_boost,2)+" bar    G "+v(6,t.peak_g,2));
    line(150,"PEDAL "+v(8,t.max_pedal,1)+" %    BRAKE "+v(10,t.max_brake,1)+" bar");
    line(174,"最低电压 "+v(5,t.min_voltage,2)+" V"+(recorder_tab_==3?(recorder_.tripScanning()?"   正在汇总...":"   保留记录范围内"):""));
  }else if(recorder_tab_==2){
    if(!history_valid_)line(65,"没有有效历史记录");else{const auto& r=history_record_;auto v=[&](int bit,float f,int n){return r.flags&(1<<bit)?String(f,n):String("--");};
      line(42,String("记录 -")+history_back_+"   行程 #"+r.session+"   +"+r.at/1000+" s");
      line(66,"车速 "+v(0,r.speed/10.f,1)+" km/h    转速 "+v(1,r.rpm,0));
      line(90,"PEDAL "+v(8,drive_record::pedalTravelPct(history_pedal_.pedal1_raw),1)+" %    RAW2 "+v(9,drive_record::pedalPct(history_pedal_.pedal2_raw),1)+" %");
      const String light=(r.flags&drive_record::kBrakeSwitchValid)?((r.flags&drive_record::kBrakeLightOn)?"ON":"OFF"):"--";
      line(114,"BRAKE "+v(10,drive_record::brakeBar(history_pedal_.brake_half_bar_offset),1)+" bar    BRAKE LIGHT "+light);
      line(138,"水温 "+v(2,r.coolant/10.f,1)+" C    油温 "+v(3,r.oil/10.f,1)+" C");line(162,"增压 "+v(4,r.boost/1000.f,2)+" bar    电压 "+v(5,r.voltage/1000.f,2)+" V");line(182,"纵向 "+v(6,r.gx/1000.f,2)+" G    横向 "+v(6,r.gy/1000.f,2)+" G");}
  }else{
    line(41,String("事件槽 ")+int(event_slot_+1)+" / 3"+(recorder_.recordingEvent()&&!recorder_.eventReady()?"   正在捕获 / 保存":""));
    const auto& context=recorder_.reviewedContext();
    if(recorder_.eventReady()){
      char clock[16];const uint32_t seconds=context.seconds;
      if(context.flags&1)snprintf(clock,sizeof(clock),"%02lu:%02lu:%02lu",(unsigned long)(seconds/3600),(unsigned long)((seconds/60)%60),(unsigned long)(seconds%60));
      else snprintf(clock,sizeof(clock),"--:--:--");
      s.setFont(&ui_fonts::chinese);s.setTextDatum(lgfx::textdatum_t::top_right);s.drawString(String("时间 ")+clock,w-12,41);s.setTextDatum(lgfx::textdatum_t::top_left);
    }
    if(!recorder_.eventReady())line(78,"无有效事件 / 正在校验");else{const auto& e=recorder_.reviewedEvent();const auto* pts=recorder_.reviewedPoints();line(65,String("行程 #")+e.session+" +"+e.at/1000+" s  "+(e.reason==100?String("G 值事件"):e.reason>=1&&e.reason<=kMetricCount?String(kMetrics[e.reason-1].chinese):String("手动标记")));
      const int left=18,right=w-18,top=97,bottom=h-46,center=(top+bottom)/2;const uint32_t start=pts[0].at,span=std::max(uint32_t(1),pts[e.count-1].at-start);s.drawLine(left,center,right,center,0x8410);int px=-1,py=0;
      for(int i=0;i<e.count;++i){if(!(pts[i].flags&1)){px=-1;continue;}const int x=left+uint64_t(pts[i].at-start)*(right-left)/span;const int y=center-constrain(pts[i].gx/1000.f,-2.f,2.f)*(bottom-top)/4;if(px>=0)s.drawWideLine(px,py,x,y,1.25f,model_.config.bar_color);px=x;py=y;}
      s.setFont(&ui_fonts::caption);s.drawString("纵向 G · ±2G · 间断为无效样本",20,bottom-10);
    }
  }
  if(!data_.fram_online){s.setFont(&ui_fonts::caption);s.setTextColor(0xBDF7);s.setTextDatum(lgfx::textdatum_t::top_left);s.drawString("FRAM 离线；当前行程只保留在内存",12,h-45);}
  s.setFont(&ui_fonts::chinese);s.setTextColor(0xBDF7);s.setTextDatum(lgfx::textdatum_t::middle_center);s.drawString(recorder_tab_==3&&recorder_.reviewNotice().length()?recorder_.reviewNotice():String(recorder_open_?"< 较新       按下切换视图       较旧 >":"按下回看；旋转翻页；Home 打开设置"),w/2,h-17);
}
