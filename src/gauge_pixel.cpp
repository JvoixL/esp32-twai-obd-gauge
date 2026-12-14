#include "gauge_ui.hpp"
#include <cstring>

namespace {
const char* pixelTitle(int id,const char* fallback){
  static const char* names[]={"COOLANT","OIL TEMP","GEN LOAD","RPM","SPEED","VOLT","CURRENT","BAT TEMP","ABS BOOST","INTAKE","HUMIDITY","WINDOW","CAN LOAD","LF PRESS","RF PRESS","LR PRESS","RR PRESS","LF TEMP","RF TEMP","LR TEMP","RR TEMP","BOOST","TORQUE"};
  return id>=0&&id<kMetricCount?names[id]:fallback;
}
uint8_t displayDecimals(int id,uint8_t original){
  if(id==0||id==7||id==9||id==11||(id>=17&&id<=20))return 0;
  return std::min(uint8_t(1),original);
}
}

void GaugeUi::drawPixelRpm(int slot,const LiveValue& live,float minimum,float maximum,const pixel_gauge::Rect& bar){
  using namespace pixel_gauge;
  if(static_only_||bar.w<8||bar.h<1)return;
  const uint32_t now=millis();const bool valid=live.fresh(now,kMetrics[3].fresh_ms)&&std::isfinite(live.value);
  const int segments=std::max(6,bar.w/12),gap=3;
  const float bar_value=pixel_rpm_bars_[slot].update(3,live.value,valid,now);
  auto& energy=pixel_rpm_[slot];energy.update(bar_value,valid,segments,minimum,maximum,now);
  const auto& config=model_.config;const float red=config.alarms[3].high,yellow=red*.85f;
  for(int n=0;n<segments;++n){
    const float value=minimum+(n+1.f)*(maximum-minimum)/segments;
    uint16_t c=value>=red?TFT_RED:value>=yellow?0xFFE0:config.bar_color;
    if(n>=energy.lit)c=0x29E9;
    else if(energy.trail&&n>=energy.lit-3&&n<energy.lit-1)c=dim(c,2,3);
    const int left=bar.x+n*bar.w/segments,right=bar.x+(n+1)*bar.w/segments;
    canvas_.fillRect(left,bar.y,right-left-gap,bar.h,c);
  }
}

void GaugeUi::drawPixelBar(const MetricView& metric,int id,const pixel_gauge::Rect& bar,
                           bool valid,uint16_t color,float display_value){
  if(static_only_||bar.w<8||bar.h<1)return;
  const int segments=std::max(6,bar.w/12),gap=3;
  const float value=valid?display_value:0.f;
  const float range=metric.scale_max-metric.scale_min;
  const int lit=valid&&range>0?
    constrain(int(std::lround((value-metric.scale_min)/range*segments)),0,segments):0;
  const int center=segments/2;
  const int negative=valid&&id==6&&metric.scale_min<0&&value<0?
    constrain(int(std::lround(value/metric.scale_min*center)),0,center):0;
  const int positive=valid&&id==6&&metric.scale_max>0&&value>0?
    constrain(int(std::lround(value/metric.scale_max*(segments-center))),0,segments-center):0;
  for(int n=0;n<segments;++n){
    const bool on=id==6?(valid&&(n==center-1||n==center||
      (value<0&&n>=center-negative&&n<center)||(value>0&&n>=center&&n<center+positive))):n<lit;
    const int left=bar.x+n*bar.w/segments,right=bar.x+(n+1)*bar.w/segments;
    canvas_.fillRect(left,bar.y,std::max(1,right-left-gap),bar.h,on?color:0x29E9);
  }
}

void GaugeUi::drawPixelCell(int slot,const MetricView& metric,int id,const pixel_gauge::Cell& cell){
  using namespace pixel_gauge;
  const auto& config=model_.config;const uint32_t now=millis();
  const bool rpm=id==3;
  const bool valid=metric.source->fresh(now,id>=0&&id<kMetricCount?kMetrics[id].fresh_ms:5000)&&std::isfinite(metric.source->value);
  const bool warning=id>=0&&id<kMetricCount&&model_.alarm(id);
  const uint16_t theme=config.pixel_color?config.pixel_color:config.bar_color;
  const uint16_t color=warning?TFT_RED:valid?theme:0x8410;
  if(draw_static_){
    const char* title=pixelTitle(id,metric.label);int height=cell.label.h;
    while(height>7&&labelWidth(title,height)>cell.label.w)--height;
    label(canvas_,title,cell.label.x,cell.label.y,height,0xA5F9);
  }
  if(static_only_)return;
  const uint8_t decimals=displayDecimals(id,metric.decimals);
  const float multiplier=decimals?10.f:1.f;
  float shown=metric.source->value;
  if(std::lround(shown*multiplier)==0)shown=0.f;
  const String text=valid?String(shown,unsigned(decimals)):"--";
  auto& state=pixel_numbers_[slot];state.update(id,text,valid,metric.source->updated_at,now);
  if(warning)state.rolling=false;
  const char* unit=strcmp(metric.unit,"C")==0?"°C":strcmp(metric.unit,"rpm")==0?"RPM":metric.unit;
  const int unit_height=14,unit_width=labelWidth(unit,unit_height);
  const int right=cell.value.x+cell.value.w,number_right=right-unit_width-12;
  int height=cell.value.h;
  while(height>7&&width(text,height)>number_right-cell.value.x)--height;
  height=monoScale(height)*7;
  const int baseline=cell.value.y+cell.value.h;
  number(canvas_,state,number_right-width(text,height),baseline-height,height,color,now);
  label(canvas_,unit,right-unit_width,baseline-14,unit_height,0xA5F9);
  if(rpm)drawPixelRpm(slot,*metric.source,metric.scale_min,metric.scale_max,cell.bar);
  else drawPixelBar(metric,id,cell.bar,valid,warning?TFT_RED:config.bar_color,
                    pixel_bars_[slot].update(id,metric.source->value,valid,now));
}

void GaugeUi::drawPixelGrid(const uint8_t* metrics,int count,bool custom){
  using namespace pixel_gauge;
  count=constrain(count,2,4);
  const auto frame=layout(count,canvas_.width(),canvas_.height());
  if(draw_static_)for(const auto& line:frame.lines)if(line.w&&line.h)
    canvas_.fillRect(line.x,line.y,line.w,line.h,0x2127);
  for(int i=0;i<count;++i){
    const int id=metrics[i];if(id>=kMetricCount)continue;
    const auto& spec=kMetrics[id];auto live=model_.value(id);
    if(id>=13&&id<=20&&!data_.tires[(id-13)%4].present)live.valid=false;
    const MetricView metric={spec.name,spec.unit,&live,custom?model_.customMinimum(i):spec.minimum,
      custom?model_.customMaximum(i):spec.maximum,spec.low,spec.high,spec.decimals,spec.severity>=2};
    drawPixelCell(i,metric,id,frame.cells[i]);
    if(id>=13&&id<=16&&!static_only_){
      const auto& tire=data_.tires[id-13];
      if(tire.present&&tire.temperature_c.fresh(millis(),15000)){
        NumberState small;small.text=String(tire.temperature_c.value,0);
        const int edge=frame.cells[i].label.x+frame.cells[i].label.w;
        const int h=14,unit_h=14;
        number(canvas_,small,edge-width(small.text,h,1)-30,
               frame.cells[i].label.y+3,h,TFT_WHITE,millis(),1);
        label(canvas_,"°C",edge-22,frame.cells[i].label.y+3,unit_h,0xBDF7);
      }
    }
  }
}

void GaugeUi::drawPixelPedals(){
  using namespace pixel_gauge;
  const auto frame=layout(2,canvas_.width(),canvas_.height());
  if(draw_static_)for(const auto& line:frame.lines)if(line.w&&line.h)
    canvas_.fillRect(line.x,line.y,line.w,line.h,0x2127);
  const MetricView pedal={"PEDAL","%",&data_.pedal_travel_pct,0,100,-1,101,0,false};
  const MetricView brake={"BRAKE","bar",&data_.brake_pressure_bar,0,120,-1,121,1,false};
  drawPixelCell(0,pedal,kMetricCount,frame.cells[0]);
  drawPixelCell(1,brake,kMetricCount+1,frame.cells[1]);
  if(static_only_)return;
  const uint32_t now=millis();
  if(data_.pedal_position_pct.fresh(now)){
    label(canvas_,"RAW",frame.cells[0].label.x+132,frame.cells[0].label.y+6,10,TFT_WHITE);
    NumberState raw;raw.text=String(data_.pedal_position_pct.value,1);
    number(canvas_,raw,frame.cells[0].label.x+171,frame.cells[0].label.y+4,19,TFT_WHITE,now);
  }
  const bool switch_fresh=now-data_.brake_light_updated_at<=2000;
  label(canvas_,switch_fresh?(data_.brake_light_on?"LIGHT ON":"LIGHT OFF"):"LIGHT NA",
        frame.cells[1].label.x+98,frame.cells[1].label.y+5,10,
        !switch_fresh?0x8410:data_.brake_light_on?TFT_RED:0x47E0);
}

void GaugeUi::drawPixelGear(){
  using namespace pixel_gauge;
  const int w=canvas_.width(),h=canvas_.height();
  auto rect=[&](int x,int y,int rw,int rh){return Rect{x*w/480,y*h/222,rw*w/480,rh*h/222};};
  const auto line=rect(174,1,1,221),gearLabel=rect(16,14,150,21),gearValue=rect(14,49,146,164);
  const auto rpmLabel=rect(190,124,270,21),bar=rect(190,207,274,10);
  if(draw_static_){
    canvas_.fillRect(line.x,line.y,line.w,line.h,0x2127);
    const auto divider=rect(174,110,306,1);canvas_.fillRect(divider.x,divider.y,divider.w,divider.h,0x2127);
    label(canvas_,"GEAR",gearLabel.x,gearLabel.y,gearLabel.h,0xA5F9);
    label(canvas_,"RPM",rpmLabel.x,rpmLabel.y,rpmLabel.h,0xA5F9);
  }
  if(!static_only_){
    auto& state=pixel_numbers_[0];state.text=gearText();state.rolling=false;
    const uint16_t color=model_.config.gear_color?model_.config.gear_color:model_.config.bar_color;
    drawPixelGearDots(state.text,gearValue.x,gearValue.y,gearValue.w,gearValue.h,color);
    NumberState rpm;rpm.text=data_.rpm.fresh(millis())?String(data_.rpm.value,0):String("--");
    const int height=42*h/222;number(canvas_,rpm,464*w/480-width(rpm.text,height),158*h/222,height,
      model_.alarm(3)?TFT_RED:(model_.config.pixel_color?model_.config.pixel_color:model_.config.bar_color),millis());
  }
  const Cell speed={rect(190,14,274,21),rect(190,47,274,49),{},100,1,false};
  const MetricView metric={"SPEED","km/h",&data_.speed_kph,0,260,0,model_.config.alarms[4].high,0,false};
  drawPixelCell(1,metric,4,speed);
  drawPixelRpm(1,data_.rpm,0,8000,bar);
}
