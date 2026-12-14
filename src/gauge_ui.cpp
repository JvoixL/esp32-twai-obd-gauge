#include "gauge_ui.hpp"
#ifndef GAUGE_HOST_PREVIEW
#include "display_device.hpp"
#endif
#include "ui_fonts.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

constexpr int kWidth = profile::kWidth;
constexpr int kHeight = profile::kHeight;
constexpr uint32_t kFrameMs = 16;
constexpr uint32_t kV1FrameMs = 50;
constexpr uint32_t kRecorderFrameMs = 100;
constexpr uint16_t kBlack = 0x0000;
constexpr uint16_t kPanel = 0x1082;
constexpr uint16_t kPanel2 = 0x18C3;
constexpr uint16_t kWhite = 0xFFFF;
constexpr uint16_t kMuted = 0xBDF7;
constexpr uint16_t kBorder = 0x8410;
constexpr uint16_t kBlue = 0x147F;
constexpr uint16_t kBlueDark = 0x001F;
constexpr uint16_t kGreen = 0x47E0;
constexpr uint16_t kRed = 0xF800;
constexpr uint16_t kRedDark = 0x7800;
constexpr float kBoostAlarmHighBar = 1.50f;
constexpr float kBoostAlarmClearBar = 1.45f;
constexpr float kBoostDisplayDeadbandBar = 0.02f;

float clamp01(float value) {
  return std::max(0.0f, std::min(1.0f, value));
}

bool lightColor(uint16_t color){
  const int r=((color>>11)&31)*255/31,g=((color>>5)&63)*255/63,b=(color&31)*255/31;
  return (r*299+g*587+b*114)/1000>=165;
}

void fillPolygonScanline(GaugeCanvas& canvas,const int16_t* points,int count,uint16_t color){
  int min_y=points[1],max_y=points[1];for(int i=1;i<count;++i){min_y=std::min(min_y,int(points[i*2+1]));max_y=std::max(max_y,int(points[i*2+1]));}
  float intersections[32];
  for(int y=min_y;y<=max_y;++y){
    const float scan_y=y+0.5f;int n=0;
    for(int i=0,j=count-1;i<count;j=i++){
      const float yi=points[i*2+1],yj=points[j*2+1];
      if((yi<=scan_y&&yj>scan_y)||(yj<=scan_y&&yi>scan_y)){
        const float xi=points[i*2],xj=points[j*2];intersections[n++]=xi+(scan_y-yi)*(xj-xi)/(yj-yi);
      }
    }
    std::sort(intersections,intersections+n);
    for(int i=0;i+1<n;i+=2){const int x0=int(std::ceil(intersections[i])),x1=int(std::floor(intersections[i+1]));if(x1>=x0)canvas.drawFastHLine(x0,y,x1-x0+1,color);}
  }
}

void drawBipolarBar(GaugeCanvas& canvas,int x,int y,int w,int h,float value,
                    float minimum,float maximum,uint16_t color){
  const int center=x+w/2,half=w/2;
  int fill=0;
  if(value<0&&minimum<0)fill=int(clamp01(value/minimum)*half);
  else if(value>0&&maximum>0)fill=int(clamp01(value/maximum)*(w-half));
  if(fill>0){
    if(value<0)canvas.fillRect(center-fill,y,fill,h,color);
    else canvas.fillRect(center,y,fill,h,color);
  }
  const int marker=std::max(5,std::min(9,h/4));
  canvas.fillRect(center-marker/2,y,marker,h,color);
}

void fillBarFromLeft(GaugeCanvas& canvas,int x,int y,int w,int h,int fill,
                     int radius,uint16_t color,uint16_t background){
  fill=std::max(0,std::min(w,fill));if(!fill)return;
  if(fill==w){canvas.fillRoundRect(x,y,w,h,radius,color);return;}
  canvas.fillRoundRect(x,y,std::min(w,fill+radius),h,radius,color);
  canvas.fillRect(x+fill,y,std::min(radius,w-fill),h,background);
}

const uint8_t* dotPattern(char value){
  static const uint8_t patterns[][7]={
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // 0
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, // 2
    {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}, // 3
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // 4
    {0x1F,0x10,0x10,0x1E,0x01,0x01,0x1E}, // 5
    {0x0E,0x10,0x10,0x1E,0x11,0x11,0x0E}, // 6
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 7
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // 8
    {0x0E,0x11,0x11,0x0F,0x01,0x01,0x0E}, // 9
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // R
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, // -
  };
  if(value>='0'&&value<='9')return patterns[value-'0'];
  return patterns[value=='R'?10:11];
}

void drawDotGear(GaugeCanvas& canvas,const String& text,int x,int y,int w,int h,
                 uint16_t color){
  // Neutral is one five-dot middle row using the exact same dot geometry as a digit.
  const int count=text=="--"?1:std::max(1,std::min(2,int(text.length()))),gap=std::max(3,h/50);
  const int char_gap=gap*3;
  int dot=(h-gap*6)/7;
  dot=std::min(dot,(w-gap*8-char_gap*(count-1))/(5*count));
  dot=std::max(3,dot);
  const int char_w=dot*5+gap*4,total=char_w*count+char_gap*(count-1);
  const int grid_h=dot*7+gap*6,start_x=x+(w-total)/2,start_y=y+(h-grid_h)/2;
  for(int n=0;n<count;++n){
    const uint8_t* rows=dotPattern(text=="--"?'-':text.length()?text[n]:'-');
    const int char_x=start_x+n*(char_w+char_gap);
    for(int row=0;row<7;++row)for(int col=0;col<5;++col)if(rows[row]&(1<<(4-col))){
      canvas.fillRoundRect(char_x+col*(dot+gap),start_y+row*(dot+gap),dot,dot,
                           std::max(1,dot/7),color);
    }
  }
}

}  // namespace

void GaugeUi::drawPixelGearDots(const String& text,int x,int y,int w,int h,uint16_t color){
  const int gap=std::max(3,h/50),dot=std::max(3,std::min((h-gap*6)/7,(w-gap*8)/5));
  const int sx=x+(w-dot*5-gap*4)/2,sy=y+(h-dot*7-gap*6)/2;
  const auto* rows=dotPattern(text=="--"?'-':text.length()?text[0]:'-');
  for(int r=0;r<7;++r)for(int c=0;c<5;++c)if(rows[r]&(1<<(4-c)))
    canvas_.fillRect(sx+c*(dot+gap),sy+r*(dot+gap),dot,dot,color);
}

GaugeUi::GaugeUi(lgfx::LGFX_Device& display, GaugeModel& model, DriveRecorder& recorder)
    : display_(display), canvas_(&display), data_(model.data), model_(model), recorder_(recorder), menu_(model) {}
bool GaugeUi::begin() {
  canvas_.setColorDepth(16);canvas_.setPsram(false);
  if(!canvas_.createSprite(kWidth,kHeight)){canvas_.setPsram(true);if(!canvas_.createSprite(kWidth,kHeight))return false;}
  canvas_.setSwapBytes(false);current_page_=model_.validPage(model_.config.boot_last?model_.config.last_page:model_.config.default_page);
  last_input_=millis();return true;
}
void GaugeUi::userInput(){last_input_=millis();return_at_=0;if(alarm_metric_>=0){model_.acknowledge();alarm_metric_=-1;}}
void GaugeUi::setPage(uint8_t p){if(p!=current_page_){
  if(isLampTestPage(current_page_))saveLampTiming(true);
  lamp_control_mode_=lamp_editing_=false;lamp_selection_=0;
  page_frame_pending_=true;
  // A non-cached page draws directly into canvas_. If navigation later returns
  // to the page represented by static_canvas_, its cache key can still match,
  // but the live canvas no longer contains that page's static background.
  // Force one complete rebuild so the band-only refresh cannot retain text
  // from the lamp, V1 or settings page.
  static_valid_=false;
}if(p!=kSettingsPage)settings_open_=false;if(p!=13)recorder_open_=false;current_page_=p;dirty_=true;page_changed_=millis();if(p==13)refreshRecorder();}
void GaugeUi::nextPage(){navigate(1);}
void GaugeUi::navigateEncoder(int8_t direction,uint8_t multiplier){
  if(!direction)return;
  if(v1_takeover_)return;
  if(isLampTestPage(current_page_)&&lamp_control_mode_){
    userInput();
    if(lamp_editing_)adjustLampTiming(current_page_-kLampTestPage,lamp_selection_,direction,multiplier);
    else lamp_selection_=uint8_t((lamp_selection_+4+(direction>0?1:-1))%4);
    dirty_=true;return;
  }
  if(settings_open_){userInput();menu_.navigateEncoder(direction,multiplier);dirty_=true;}
  else navigate(direction);
}
void GaugeUi::previousPage(){navigate(-1);}
void GaugeUi::navigate(int8_t d){
  if(!d)return;userInput();
  if(v1_takeover_)return;
  if(settings_open_){menu_.navigate(d);dirty_=true;return;}
  if(current_page_==13&&recorder_open_){
    if(recorder_tab_==3){recorder_.adjacentTrip(d);dirty_=true;return;}
    if(recorder_tab_==1)event_slot_=(event_slot_+3+(d>0?1:-1))%3;
    else if(recorder_tab_>=2)history_back_=constrain(int(history_back_)+(d>0?1:-1),0,std::max(0,int(data_.record_count)-1));
    else recorder_tab_=1;
    refreshRecorder();dirty_=true;return;
  }
  // Keep stored page IDs stable; only move Settings to the last navigation slot.
  int position=current_page_==kSettingsPage?kPageCount-1:
    current_page_>kSettingsPage?current_page_-1:current_page_;
  while(d>0?position<kPageCount-1:position>0){
    position+=d>0?1:-1;
    const int p=position==kPageCount-1?kSettingsPage:
      position>=kSettingsPage?position+1:position;
    if(model_.pageEnabled(p)){setPage(p);return;}
  }
}
void GaugeUi::confirm(){
  userInput();
  if(isLampTestPage(current_page_)){
    const uint8_t group=current_page_-kLampTestPage;
    if(!lamp_control_mode_){lamp_control_mode_=true;lamp_editing_=false;lamp_selection_=0;}
    else if(lamp_selection_<3){lamp_editing_=!lamp_editing_;if(!lamp_editing_)saveLampTiming(true);}
    else queueLampToggle(group);
  }
  else if(current_page_==kSettingsPage){settings_open_=true;menu_.confirm();}
  else if(current_page_==11){if(!settings_open_){settings_open_=true;menu_.openTrend();static_valid_=false;}else{menu_.confirm();if(menu_.trendExited())settings_open_=false;}}
  else if(current_page_==13){if(!recorder_open_)recorder_open_=true;else recorder_tab_=(recorder_tab_+1)%4;refreshRecorder();}
  dirty_=true;
}
void GaugeUi::back(){
  userInput();if(v1_takeover_)return;else if(isLampTestPage(current_page_)&&lamp_control_mode_){saveLampTiming(true);lamp_control_mode_=lamp_editing_=false;}else if(settings_open_){if(menu_.back()||menu_.trendExited())settings_open_=false;}else if(recorder_open_){recorder_open_=false;}else setPage(kSettingsPage);dirty_=true;
}
void GaugeUi::activateV1(){if(current_page_==kV1Page&&!data_.v1.active)v1_activate_requested_=true;dirty_=true;}
bool GaugeUi::consumeV1ActivateRequest(){const bool value=v1_activate_requested_;v1_activate_requested_=false;return value;}
bool GaugeUi::consumeV1ExitRequest(){const bool value=v1_exit_requested_;v1_exit_requested_=false;return value;}
void GaugeUi::activateSetting(){menu_.confirm();}
void GaugeUi::adjustLampTiming(uint8_t group,uint8_t parameter,int8_t direction,uint8_t multiplier){
  if(group>=VehicleData::kLampTestModeCount||parameter>=3||!direction)return;
  auto& timing=data_.lamp_timing[group];const int step=direction>0?1:-1;
  if(parameter==0){
    const uint16_t total=timing.on_ms+timing.return_ms;
    int hz_x10=constrain(int(lroundf(10000.0f/std::max<uint16_t>(1,total))),10,100);
    hz_x10=constrain(hz_x10+step*std::max(1,int(multiplier)),10,100);
    const uint16_t period=uint16_t(lroundf(10000.0f/hz_x10));
    timing.on_ms=(period+1)/2;timing.return_ms=period/2;
  }else{
    uint16_t& value=parameter==1?timing.on_ms:timing.return_ms;
    const int amount=multiplier>=5?100:multiplier>=2?10:1;
    value=uint16_t(constrain(int(value)+step*amount,1,5000));
  }
  model_.config.lamp_on_ms[group]=timing.on_ms;model_.config.lamp_return_ms[group]=timing.return_ms;
  lamp_save_at_=millis()+800;
  data_.lamp_test[group].status=(data_.lamp_test_mask&(1u<<group))?"TIMING NEXT":"READY";
  Serial.printf("LAMP_INPUT group=%u event=timing on_ms=%u return_ms=%u\n",group,timing.on_ms,timing.return_ms);
}
void GaugeUi::saveLampTiming(bool immediate){
  if(!lamp_save_at_)return;
  if(!immediate&&int32_t(millis()-lamp_save_at_)<0)return;
  if(model_.save())lamp_save_at_=0;
  else lamp_save_at_=millis()+2000;
}
void GaugeUi::queueLampToggle(uint8_t group){
  if(group>=VehicleData::kLampTestModeCount)return;
  data_.lamp_toggle_requests|=uint8_t(1u<<group);data_.lamp_test[group].status="QUEUED";
  Serial.printf("LAMP_INPUT group=%u slot=%u event=toggle\n",group,group);
}
void GaugeUi::touchTap(int16_t x,int16_t y){
  userInput();if(v1_takeover_){return;}else if(current_page_==kV1Page){return;}
  else if(isLampTestPage(current_page_)){
    if(x>=0&&x<kWidth&&y>=40&&y<104){
      const uint8_t group=current_page_-kLampTestPage;
      const int card=std::min(2,int(x)*3/kWidth);
      const int local=x-card*(kWidth/3);const int direction=local>=kWidth/6?1:-1;
      adjustLampTiming(group,card,direction,card?2:1);
    }else if(y>=108&&y<190&&x>=0&&x<kWidth){
      queueLampToggle(current_page_-kLampTestPage);
    }
  }
  else if(current_page_==kSettingsPage){
    if(!settings_open_)settings_open_=true;
    else if((y<35&&x<90)||(y>kHeight-35&&x<kWidth/4)){back();return;}
    else menu_.tap(x,y);
  }
  else if(current_page_==11){if(!settings_open_){settings_open_=true;menu_.openTrend();static_valid_=false;}else{menu_.tap(x,y);if(menu_.trendExited())settings_open_=false;}}
  else if(current_page_==13){if(y<38){recorder_tab_=std::min(3,int(x)*4/kWidth);recorder_open_=true;refreshRecorder();}else if(y>kHeight-36){if(x<kWidth/3)navigate(-1);else if(x>2*kWidth/3)navigate(1);else confirm();}else confirm();}
  else if(current_page_==kLampCurrentPage&&x>=4+kWidth/3&&x<4+2*kWidth/3-8&&y>=30&&y<84){
    model_.lamp_current_hz=model_.lamp_current_hz==1?5:model_.lamp_current_hz==5?10:1;
    model_.save();
  }
  else if(x>kWidth-60&&y<40)setPage(kSettingsPage);
  else if(alarm_metric_>=0)model_.acknowledge();
  dirty_=true;
}
void GaugeUi::touchDrag(int16_t delta_y,bool end){
  userInput();if(v1_takeover_||(current_page_!=kSettingsPage&&!(current_page_==11&&settings_open_)))return;
  settings_open_=true;menu_.drag(delta_y,end);dirty_=true;
}
void GaugeUi::touchSwipe(int8_t direction){
  userInput();if(v1_takeover_)return;
  if((current_page_==kSettingsPage&&settings_open_)||(current_page_==11&&settings_open_)){
    if(current_page_==kSettingsPage&&menu_.atRoot()){
      settings_open_=false;navigate(-1);return;
    }
    menu_.horizontal(direction);if(menu_.trendExited())settings_open_=false;dirty_=true;return;
  }
  if(current_page_==kSettingsPage){navigate(-1);return;}
  navigate(direction);
}
void GaugeUi::tick(){
  saveLampTiming();if(menu_.tick())dirty_=true;style_=model_.config.style;touch_enabled_=model_.config.touch;
  if(v1_takeover_)return;
  const uint32_t now=millis();const int target=model_.takeover();
  if(target>=0&&!settings_open_&&model_.pageEnabled(kMetrics[target].page)){
    if(alarm_metric_<0){prior_page_=current_page_;return_at_=0;}
    if(target!=alarm_metric_){alarm_metric_=target;setPage(kMetrics[target].page);}
  }
  else if(alarm_metric_>=0){alarm_metric_=-1;if(model_.config.alarm_return)return_at_=now+model_.config.alarm_return_seconds*1000UL;}
  if(return_at_&&int32_t(now-return_at_)>=0){return_at_=0;setPage(model_.validPage(prior_page_));}
  if(!settings_open_&&!recorder_open_&&alarm_metric_<0&&model_.config.page_return&&now-last_input_>model_.config.page_return_seconds*1000UL&&current_page_!=model_.validPage(model_.config.default_page)){setPage(model_.validPage(model_.config.default_page));last_input_=now;}
  if(page_changed_&&now-page_changed_>3000&&current_page_<kPageCount&&alarm_metric_<0){page_changed_=0;if(model_.config.last_page!=current_page_){model_.config.last_page=current_page_;model_.save();}}
}

void GaugeUi::setTouchEnabled(bool enabled) {
  touch_enabled_ = enabled;
  dirty_ = true;
}

bool GaugeUi::consumeSettingsChanged() {
  const bool changed = settings_changed_;
  settings_changed_ = false;
  return changed;
}

void GaugeUi::toggleStyle() {
  style_ = style_ == 1 ? 2 : 1;
  dirty_ = true;
}

void GaugeUi::setStyle(uint8_t style) {
  style_ = style == 2 ? 2 : 1;
  dirty_ = true;
}

bool GaugeUi::speedAlarm() const {
  return model_.alarm(4);
}

bool GaugeUi::rpmAlarm() const {
  return model_.alarm(3);
}

bool GaugeUi::boostAlarm() const {return model_.alarm(21);}

void GaugeUi::render(bool force) {
  tick();
  const uint32_t now = millis();
  const uint32_t frame_interval=v1_takeover_||current_page_==kV1Page?kV1FrameMs:
    current_page_==13?kRecorderFrameMs:kFrameMs;
  if (!force && !dirty_ && now - last_render_at_ < frame_interval) return;
  const uint32_t render_started_us=micros();

  // Reset animation ownership on page, layout or selected metric changes.
  uint32_t layout=2166136261u;auto layoutMix=[&](uint8_t v){layout=(layout^v)*16777619u;};
  layoutMix(current_page_);layoutMix(style_);layoutMix(model_.config.custom_cells);layoutMix(model_.config.custom_style);
  for(auto id:model_.config.custom_metrics)layoutMix(id);
  if(layout!=pixel_layout_key_){
    for(auto& state:pixel_numbers_)state=pixel_gauge::NumberState{};
    for(auto& state:pixel_rpm_)state=pixel_gauge::RpmState{};
    for(auto& state:rolling_numbers_)state.reset();
    for(auto& state:large_bars_)state.reset();
    for(auto& state:custom_bars_)state.reset();
    for(auto& state:pixel_bars_)state.reset();
    for(auto& state:pixel_rpm_bars_)state.reset();
    pixel_layout_key_=layout;
  }

  auto drawPage=[&](){
  if(v1_takeover_){drawV1();return;}
  const MetricView coolant = {"COOLANT", "°C", &data_.coolant_c, -40, 140, -40, 115, 0, true};
  const MetricView oil = {"OIL TEMP", "°C", &data_.oil_c, -40, 160, -40, 135, 1, true};
  const MetricView battery = {"BATTERY", "V", &data_.battery_v, 9, 16, 11.5f, 15, 1, false};
  const MetricView current = {"CURRENT", "A", &data_.battery_a, -80, 80, -70, 70, 1, false};
  const MetricView generator = {"GEN LOAD", "%", &data_.generator_load_pct, 0, 100, -1, 101, 0, false};
  const MetricView bat_temp = {"BAT TEMP", "°C", &data_.battery_temp_c, -40, 100, -40, 80, 0, false};
  const MetricView speed = {"SPEED", "km/h", &data_.speed_kph, 0, 260, -1, 120, 0, false};
  LiveValue load;
  load.set(data_.diag_load_pct, now);
  const MetricView can_load = {"CAN LOAD", "%", &load, 0, 25, -1, 101, 0, false};
  const MetricView boost = {"BOOST ABS", "bar", &data_.boost_bar_abs, 0.0f, 4.0f,
                            -99.0f, 4.0f, 2, false};
  const MetricView intake = {"INTAKE TEMP", "°C", &data_.intake_temp_c, -40, 100, -40, 80, 0, false};

  switch (current_page_) {
    case 0: drawStandard(coolant, oil); break;
    case 1: drawStandard(battery, current); break;
    case 2: drawStandard(generator, bat_temp); break;
    case 3: drawStandard(speed, can_load); break;
    case 4: drawStandard(speed, coolant); break;
    case 5: drawTpms(); break;
    case 6: drawGear(); break;
    case 7: drawGps(); break;
    case 8: drawEnvironment(); break;
    case 9: drawStandard(boost, intake); break;
    case 10: drawTime(); break;
    case 11: if(settings_open_)drawSettings();else drawTrend();break;
    case 12: drawMotion(); break;
    case 13: drawRecorder(); break;
    case 14: {const MetricView torque={"TORQUE","Nm",&data_.torque_nm,0,500,0,500,1,false};const MetricView rpm={"RPM","rpm",&data_.rpm,0,8000,0,4500,0,true};drawStandard(torque,rpm);break;}
    case kCustomPage: drawCustom(); break;
    case kPedalPage: drawPedals(); break;
    case kV1Page: drawV1(); break;
    case kLampTestPage:
    case kReverseLampTestPage:
    case kFrontFogTestPage: drawLampTest(); break;
    case kLampCurrentPage: drawLampCurrent(); break;
    case kPaddleTestPage: drawPaddleTest(); break;
    default: drawSettings(); break;
  }
  };
  // Restore a cached static layer, then draw live content. Allocation failure
  // renders both layers directly so the display still works without this cache.
  // Display a new page once before rebuilding its PSRAM static cache. Rapid
  // encoder steps can then replace the page without copying an unused frame.
  const bool eligible=!page_frame_pending_&&static_cache_enabled_&&
    (current_page_<kDataPages||current_page_==kPedalPage)&&!v1_takeover_&&!settings_open_;
  if(eligible&&!static_canvas_.getBuffer()){
    static_canvas_.setColorDepth(16);static_canvas_.setPsram(true);static_canvas_.createSprite(kWidth,kHeight);
  }
  bool static_rebuilt=false;
  if(eligible&&static_canvas_.getBuffer()){
    uint32_t key=2166136261u;auto mix=[&](uint8_t v){key=(key^v)*16777619u;};
    const auto* bytes=reinterpret_cast<const uint8_t*>(&model_.config);
    for(size_t i=0;i<sizeof(model_.config);++i)mix(bytes[i]);mix(current_page_);mix(style_);mix(recorder_tab_);
    bool flashing=false;for(int i=0;i<kMetricCount;++i){mix(model_.alarm(i));if(model_.alarm(i)&&kMetrics[i].severity>=2)flashing=true;}
    if(flashing)mix((now/125)&1);
    const size_t size=size_t(kWidth)*kHeight*2;
    if(force||!static_valid_||key!=static_key_){
      canvas_.fillScreen(kBlack);draw_static_=true;static_only_=true;drawPage();
      memcpy(static_canvas_.getBuffer(),canvas_.getBuffer(),size);static_key_=key;static_valid_=true;static_rebuilt=true;++data_.static_builds;
    }else ++data_.static_reuses;
    const bool large_standard=style_==1&&((current_page_<=4)||current_page_==9||current_page_==14);
    if(!static_rebuilt){
      if(large_standard){
        auto restoreBand=[&](int y,int h){memcpy(static_cast<uint16_t*>(canvas_.getBuffer())+size_t(y)*kWidth,
          static_cast<const uint16_t*>(static_canvas_.getBuffer())+size_t(y)*kWidth,size_t(h)*kWidth*2);};
        restoreBand(profile::kLargeDisplay?40:32,profile::kLargeDisplay?61:45);
        restoreBand(profile::kLargeDisplay?149:115,profile::kLargeDisplay?61:45);
        if(current_page_==9)restoreBand(profile::kLargeDisplay?4:3,30);
      }else memcpy(canvas_.getBuffer(),static_canvas_.getBuffer(),size);
    }
    draw_static_=false;static_only_=false;drawPage();
  }else {
    const bool settings=current_page_==kSettingsPage||(current_page_==11&&settings_open_);
    const uint32_t menu_key=settings?menu_.viewKey():0xffffffffu;
    const bool first_page_frame=page_frame_pending_;
    draw_menu_header_=!settings||!menu_.partialFrameSafe()||force||first_page_frame||menu_key!=last_menu_view_key_;
    canvas_.fillRect(0,draw_menu_header_?0:35,kWidth,kHeight-(draw_menu_header_?0:35),kBlack);
    draw_static_=true;static_only_=false;drawPage();last_menu_view_key_=menu_key;
  }
  drawPageProgress();
  ++data_.render_count;

#ifndef GAUGE_HOST_PREVIEW
  const uint32_t push_started_us=micros();
  data_.ui_draw_us=push_started_us-render_started_us;
  data_.ui_draw_max_us=std::max(data_.ui_draw_max_us,data_.ui_draw_us);
  // Live partial updates never wait for TE: response latency takes priority.
  // Keep synchronization only for forced/full page transitions.
  if(force||page_frame_pending_)
    static_cast<DisplayDevice&>(display_).waitForTearingSync();
  const bool large_standard=eligible&&style_==1&&((current_page_<=4)||current_page_==9||current_page_==14);
  if(!force&&!static_rebuilt&&large_standard){
    auto pushBand=[&](int y,int h){display_.pushImage(0,y,kWidth,h,
      static_cast<const uint16_t*>(canvas_.getBuffer())+size_t(y)*kWidth);};
    pushBand(profile::kLargeDisplay?40:32,profile::kLargeDisplay?61:45);
    pushBand(profile::kLargeDisplay?149:115,profile::kLargeDisplay?61:45);
    if(current_page_==9)pushBand(profile::kLargeDisplay?4:3,30);
  }else if(!force&&current_page_==kSettingsPage&&menu_.partialFrameSafe()&&!draw_menu_header_){
    display_.pushImage(0,35,kWidth,kHeight-35,
      static_cast<const uint16_t*>(canvas_.getBuffer())+size_t(35)*kWidth);
  }else canvas_.pushSprite(0,0);
  data_.ui_push_us=micros()-push_started_us;
  data_.ui_push_max_us=std::max(data_.ui_push_max_us,data_.ui_push_us);
#else
  data_.ui_draw_us=micros()-render_started_us;data_.ui_push_us=0;
#endif
  data_.frame_ms=millis()-now;
  static uint32_t fps_at=0,frames=0;++frames;if(now-fps_at>=1000){data_.fps=frames*1000.0f/(now-fps_at);frames=0;fps_at=now;}
  last_render_at_ = now;
  page_frame_pending_ = false;
  dirty_ = false;
}

void GaugeUi::drawStandard(const MetricView& top, const MetricView& bottom) {
  if (style_ == 1) {
    drawLargeBar(top, profile::kLargeDisplay ? 4 : 3);
    drawLargeBar(bottom, profile::kLargeDisplay ? 113 : 86);
  } else {
    const uint8_t ids[]={uint8_t(model_.metricFor(top.source)),uint8_t(current_page_==3?12:model_.metricFor(bottom.source))};
    drawPixelGrid(ids,2);
  }
}

void GaugeUi::drawPageProgress(){
  if(v1_takeover_||current_page_>=kPageCount)return;
  int count=0,position=0;
  for(uint8_t page=0;page<kPageCount;++page){
    if(page==kSettingsPage||!model_.pageEnabled(page))continue;
    ++count;if(page==current_page_)position=count;
  }
  ++count;if(current_page_==kSettingsPage)position=count;
  const int length=std::max(1,position*kWidth/count);
  canvas_.fillRect(0,0,length,1,0x6C56); // Muted blue-grey, RGB approx. 107/138/181.
}

void GaugeUi::drawLargeBar(const MetricView& metric, int card_y) {
  const int x = profile::kLargeDisplay ? 4 : 3;
  const int w = kWidth - x * 2;
  const int h = profile::kLargeDisplay ? 105 : 80;
  const bool warning = alarmed(metric);
  const bool flash_off = metric.critical && warning && ((millis() / 125) & 1);
  const uint16_t card = warning && metric.critical && !flash_off ? kRedDark : kPanel;
  if(draw_static_){canvas_.fillRoundRect(x, card_y, w, h, 8, card);
  canvas_.drawRoundRect(x, card_y, w, h, 8, kBorder);

  canvas_.setFont(&ui_fonts::label);
  canvas_.setTextDatum(lgfx::textdatum_t::top_left);
  canvas_.setTextColor(kWhite, card);
  canvas_.drawString(metric.label, profile::kLargeDisplay ? 16 : 12,
                     card_y + (profile::kLargeDisplay ? 8 : 5));
  }
  if(static_only_)return;
  drawBoostStatus(metric,card_y+8);

  const uint32_t now=millis();const int metric_id=model_.metricFor(metric.source);
  const bool fresh=metric.source->fresh(now,metric_id>=0?kMetrics[metric_id].fresh_ms:5000)&&std::isfinite(metric.source->value);
  const float display_value=metric.source->value;
  const float bar_value=large_bars_[card_y<kHeight/2?0:1].update(
    reinterpret_cast<uintptr_t>(metric.source),display_value,fresh,now);
  float fraction=fresh
    ?clamp01((bar_value-metric.scale_min)/(metric.scale_max-metric.scale_min)):0.f;
  const uint16_t fill_color=warning?kRed:model_.config.bar_color;
  const int bar_x = profile::kLargeDisplay ? 12 : 8;
  const int bar_w = kWidth - bar_x * 2;
  const int bar_h = profile::kLargeDisplay ? 61 : 45;
  const int bar_y = card_y + (profile::kLargeDisplay ? 36 : 29);
  canvas_.fillRoundRect(bar_x, bar_y, bar_w, bar_h, 7, kBlack);
  int fill_pixels=0;
  if(metric.source==&data_.battery_a&&fresh){
    drawBipolarBar(canvas_,bar_x,bar_y,bar_w,bar_h,bar_value,
                   metric.scale_min,metric.scale_max,fill_color);
  }else{
  int fill = warning && metric.source==&data_.speed_kph ? bar_w : static_cast<int>(fraction * bar_w);
  if (fill > 0) {
    fill = std::max(fill, 14);
    fill_pixels=std::min(bar_w,fill);
    fillBarFromLeft(canvas_,bar_x,bar_y,bar_w,bar_h,fill_pixels,7,fill_color,kBlack);
  }
  }
  canvas_.drawRoundRect(bar_x, bar_y, bar_w, bar_h, 7, kBorder);
  const int fill_edge=metric.source==&data_.battery_a?-1:bar_x+fill_pixels;
  drawValue(metric,bar_x+bar_w/2,bar_y+bar_h/2,true,kWhite,fill_edge,fill_color);
}

void GaugeUi::drawValue(const MetricView& metric, int x, int y, bool large,
                        uint16_t color,int fill_edge,uint16_t fill_color) {
  (void)large;
  const auto* number_font=profile::kLargeDisplay?&ui_fonts::number:&ui_fonts::medium;
  canvas_.setFont(number_font);
  canvas_.setTextColor(color);
  const String text = valueText(metric);
  const int value_width = canvas_.textWidth(text);
  canvas_.setFont(&ui_fonts::medium);
  const int unit_width=canvas_.textWidth(metric.unit);
  const int gap=metric.unit[0]?8:0;
  const int left=x-(value_width+gap+unit_width)/2;
  const int unit_left=left+value_width+gap;
  uint16_t value_color=color,unit_color=color;
  if(fill_edge>=0&&lightColor(fill_color)){
    value_color=fill_edge>=left+value_width/2?kBlack:kWhite;
    unit_color=fill_edge>=unit_left+unit_width/2?kBlack:kWhite;
  }
  canvas_.setTextDatum(lgfx::textdatum_t::middle_left);
  int ink_top=0,ink_bottom=0,value_y=y;
  if(number_font->inkBounds(text.c_str(),ink_top,ink_bottom))
    value_y+=number_font->height()/2-(ink_top+ink_bottom)/2;
  const uint8_t slot=y<kHeight/2?0:1;
  drawRollingText(slot,text,left+value_width/2,value_y,number_font,value_color,
                  0,y-number_font->height()/2-4,kWidth,number_font->height()+8,
                  lgfx::textdatum_t::middle_center);
  drawUnit(metric.unit,unit_left,y+3,kBlack,unit_color);
}

void GaugeUi::drawRollingText(uint8_t slot,const String& text,int x,int y,
                              const lgfx::IFont* font,uint16_t color,
                              int clip_x,int clip_y,int clip_w,int clip_h,
                              lgfx::textdatum_t datum){
  if(slot>=sizeof(rolling_numbers_)/sizeof(rolling_numbers_[0]))return;
  auto& state=rolling_numbers_[slot];state.update(text,millis());
  canvas_.setFont(font);canvas_.setTextColor(color);canvas_.setTextDatum(datum);
  canvas_.setClipRect(clip_x,clip_y,clip_w,clip_h);
  canvas_.drawString(state.text,x,y);
  canvas_.clearClipRect();
}

void GaugeUi::drawUnit(const char* unit, int x, int y, uint16_t background,
                       uint16_t color) {
  (void)background;
  canvas_.setFont(&ui_fonts::medium);
  canvas_.setTextDatum(lgfx::textdatum_t::middle_left);
  canvas_.setTextColor(color);
  canvas_.drawString(unit, x, y);
}

void GaugeUi::drawTemperatureValue(const LiveValue& value, int decimals, int x,
                                   int y, uint16_t background, bool large,
                                   uint8_t animation_slot) {
  (void)background;
  const auto* font=large ? static_cast<const lgfx::IFont*>(&ui_fonts::custom64)
                         : static_cast<const lgfx::IFont*>(&ui_fonts::medium);
  canvas_.setFont(font);canvas_.setTextColor(kWhite);
  const String text =
      value.fresh(millis(), 90000)
          ? String(value.value, static_cast<unsigned int>(decimals))
          : "--";
  const int value_width = canvas_.textWidth(text);
  drawRollingText(animation_slot,text,x-10,y,font,kWhite,x-kWidth/4,70,kWidth/2,125,
                  lgfx::textdatum_t::middle_center);
  drawUnit("°C", x - 10 + value_width / 2 + 5, y + 2, background);
}

bool GaugeUi::alarmed(const MetricView& metric) const {
  const int id=model_.metricFor(metric.source);return id>=0&&model_.alarm(id);
}

uint16_t GaugeUi::accentFor(const MetricView& metric) const {
  return alarmed(metric) ? kRed : model_.config.bar_color;
}

String GaugeUi::valueText(const MetricView& metric) const {
  const int id=model_.metricFor(metric.source);
  if (!metric.source->fresh(millis(),id>=0?kMetrics[id].fresh_ms:5000)) return "--";
  float value = metric.source->value;
  if (metric.source == &data_.battery_a && std::fabs(value) < 0.05f)
    value = 0.0f;
  if (metric.source == &data_.boost_bar_gauge &&
      std::fabs(value) <= kBoostDisplayDeadbandBar) {
    value = 0.0f;
  }
  return String(value,
                static_cast<unsigned int>(metric.decimals));
}

void GaugeUi::drawTpms() {
  if(style_==2){const uint8_t ids[]={13,14,15,16};drawPixelGrid(ids,4);return;}
  const int gap=6, margin=4, cw=(kWidth-2*margin-gap)/2, ch=(kHeight-2*margin-gap)/2;
  for(int i=0;i<4;++i){
    const int x=margin+(i&1)*(cw+gap),y=margin+(i>>1)*(ch+gap);
    const auto& tire=data_.tires[i];
    const bool valid=tire.present&&tire.pressure_bar.fresh(millis(),90000);
    const bool temp=tire.present&&tire.temperature_c.fresh(millis(),90000);
    const uint16_t bg=model_.alarm(13+i)?kRed:kBlack;
    if(draw_static_){canvas_.fillRoundRect(x,y,cw,ch,7,bg);canvas_.drawRoundRect(x,y,cw,ch,7,kBorder);}
    if(static_only_)continue;
    const String pressure=valid?String(tire.pressure_bar.value,1):"--";
    canvas_.setFont(&ui_fonts::number);
    drawRollingText(i*2,pressure,x+10,y+5,&ui_fonts::number,valid?kGreen:kMuted,
                    x+2,y+2,cw-4,ch-4,lgfx::textdatum_t::top_left);
    int pw=canvas_.textWidth(pressure);canvas_.setFont(&ui_fonts::medium);
    canvas_.drawString("bar",x+10+pw+6,y+18);
    const String temperature=temp?String(tire.temperature_c.value,0):"--";
    canvas_.setTextColor(kWhite);canvas_.setFont(&ui_fonts::medium);
    const int unitWidth=canvas_.textWidth("°C");
    canvas_.setTextDatum(lgfx::textdatum_t::bottom_right);
    canvas_.drawString("°C",x+cw-9,y+ch-12);
    drawRollingText(i*2+1,temperature,x+cw-9-unitWidth-5,y+ch-6,
                    &ui_fonts::number,kWhite,x+2,y+2,cw-4,ch-4,
                    lgfx::textdatum_t::bottom_right);
  }
}

String GaugeUi::gearText() const {
  if (millis() - data_.gear_updated_at > 3000) return "--";
  if (data_.clutch_pressed || data_.waiting_for_gear || millis()-data_.clutch_updated_at>3000) return "--";
  if (data_.engaged_gear == -1) return "R";
  if (data_.engaged_gear >= 1 && data_.engaged_gear <= 8)
    return String(data_.engaged_gear);
  return "--";
}

void GaugeUi::drawPedals(){
  if(style_==2){drawPixelPedals();return;}
  const MetricView pedal={"PEDAL TRAVEL","%",&data_.pedal_travel_pct,0,100,-1,101,1,false};
  const MetricView brake={"BRAKE PRESS","bar",&data_.brake_pressure_bar,-1,120,-99,121,1,false};
  drawLargeBar(pedal,profile::kLargeDisplay?4:3);
  drawLargeBar(brake,profile::kLargeDisplay?113:86);
  if(static_only_)return;
  const bool fresh=millis()-data_.brake_light_updated_at<=2000;
  canvas_.setFont(&ui_fonts::label);canvas_.setTextDatum(lgfx::textdatum_t::top_right);
  canvas_.setTextColor(!fresh?0xbdf7:data_.brake_light_on?0xf800:0x47e0);
  canvas_.drawString(!fresh?"BRAKE LIGHT --":data_.brake_light_on?"BRAKE LIGHT ON":"BRAKE LIGHT OFF",
                     profile::kWidth-16,profile::kLargeDisplay?121:91);
  canvas_.setTextColor(kMuted);
  canvas_.drawString(data_.pedal_position_pct.fresh(millis())?
                     String("RAW ")+String(data_.pedal_position_pct.value,1)+"%":"RAW --",
                     profile::kWidth-16,profile::kLargeDisplay?12:10);
}

void GaugeUi::drawV1(){
  auto sx=[](int x){return x*profile::kWidth/480;};
  auto sy=[](int y){return y*profile::kHeight/222;};
  // Retain the last confirmed lamp state through diagnostic gaps so the arrow
  // cadence does not jump between 1 and 5 Hz when a 5F read is delayed.
  // 02C1 is button illumination, an indirect lighting proxy. Enter night
  // after two positive samples; require a full minute of zeroes to leave it.
  // Re-rendering the same 10 s sample must not count twice.
  if(data_.switch_illumination_valid&&
     data_.switch_illumination_updated_at!=v1_light_sample_at_){
    v1_light_sample_at_=data_.switch_illumination_updated_at;
    const bool sample=data_.switch_illumination_raw>0;
    if(sample==v1_lights_on_)v1_light_candidate_count_=0;
    else if(sample==v1_light_candidate_)++v1_light_candidate_count_;
    else {v1_light_candidate_=sample;v1_light_candidate_count_=1;}
    if(v1_light_candidate_count_>=(sample?2:6)){
      v1_lights_on_=sample;v1_light_candidate_count_=0;
    }
  }
  const bool lights_on=v1_lights_on_;
  const uint16_t red=0xf9c4,dim_red=0x7924,orange=0xfe09,green=0x27e8;
  const uint16_t border=0x73d0,divider=0x530d;
  canvas_.fillScreen(0x0000);canvas_.drawRoundRect(sx(3),sy(3),sx(474),sy(216),std::max(4,sx(9)),border);
  if(!data_.v1.active){
    canvas_.setTextDatum(lgfx::textdatum_t::middle_center);canvas_.setTextColor(0xffff);
    canvas_.setFont(&ui_fonts::medium);canvas_.setTextSize(2);canvas_.drawString("V1",profile::kWidth/2,sy(58));canvas_.setTextSize(1);
    canvas_.setFont(&ui_fonts::medium);canvas_.drawString("BLUETOOTH DISPLAY",profile::kWidth/2,sy(135));
    canvas_.setFont(&ui_fonts::label);canvas_.setTextColor(0xbdf7);
    canvas_.drawString("PRESS SW TO DISMISS ALERT",profile::kWidth/2,sy(190));return;
  }
  if(!data_.v1.connected){
    canvas_.setTextDatum(lgfx::textdatum_t::middle_center);canvas_.setTextColor(data_.v1.connected?green:0xffff);
    canvas_.setFont(&ui_fonts::medium);canvas_.drawString(data_.v1.status,profile::kWidth/2,profile::kHeight/2-12);
    canvas_.setFont(&ui_fonts::label);canvas_.setTextColor(0xbdf7);
    canvas_.drawString("HOLD ENCODER / HOME TO EXIT",profile::kWidth/2,profile::kHeight/2+34);return;
  }
  canvas_.drawFastVLine(sx(279),sy(12),sy(199),divider);
  canvas_.setTextDatum(lgfx::textdatum_t::top_left);canvas_.setTextColor(0xffff);
  if(data_.v1.alert){
    char frequency[12];snprintf(frequency,sizeof(frequency),"%.3f",data_.v1.frequency_ghz);
    canvas_.setFont(&ui_fonts::number);canvas_.drawString(frequency,sx(16),sy(14));
    const int unit_x=sx(16)+canvas_.textWidth(frequency)+sx(8);
    const auto& unit_font=profile::kLargeDisplay?ui_fonts::medium:ui_fonts::label;
    int number_top=0,number_bottom=0,unit_top=0,unit_bottom=0;
    ui_fonts::number.inkBounds(frequency,number_top,number_bottom);
    unit_font.inkBounds("GHz",unit_top,unit_bottom);
    canvas_.setFont(&unit_font);
    canvas_.drawString("GHz",unit_x,sy(14)+number_bottom-unit_bottom);
  }
  // The real V1 mode occupies the same red digit window as the alarm count.
  // Keep it blank-like until infDisplayData supplies a mode; never invent A.
  canvas_.setFont(profile::kLargeDisplay?&ui_fonts::v1_mode:&ui_fonts::v1_mode_small);
  canvas_.setTextColor(red);canvas_.setTextDatum(lgfx::textdatum_t::top_right);
  const String digit=data_.v1.alert?String(data_.v1.bogey_count):String(data_.v1.mode_valid?data_.v1.mode:'-');
  canvas_.drawString(digit,sx(242),sy(92));
  if(data_.v1.alert){
  const char* band=data_.v1.band==VehicleData::V1Band::kKa?"Ka":data_.v1.band==VehicleData::V1Band::kK?"K":data_.v1.band==VehicleData::V1Band::kX?"X":"LASER";
  canvas_.setFont(&ui_fonts::custom64);canvas_.setTextColor(data_.v1.band==VehicleData::V1Band::kKa?orange:0xffff);
  canvas_.setTextDatum(lgfx::textdatum_t::top_left);
  canvas_.drawString(band,sx(16),sy(99));
  const auto rgb565=[](unsigned rgb)->uint16_t{
    return ((rgb>>8)&0xf800)|((rgb>>5)&0x07e0)|((rgb>>3)&0x001f);
  };
  const uint16_t signal_colors[]={rgb565(0xc5dc78),rgb565(0xdce56a),
    rgb565(0xefe85d),rgb565(0xf7d448),rgb565(0xf2ad36),rgb565(0xe97c30),
    rgb565(0xdc482b),rgb565(0xca3028)};
  for(int i=0;i<8;++i){
    const uint16_t color=i<data_.v1.strength?signal_colors[i]:0x2104;
    canvas_.fillRoundRect(sx(14+i*32),sy(184),sx(28),sy(12),std::max(1,sx(2)),color);
  }
  }

  const int up_src[]={379,16,453,99,452,105,448,109,420,109,420,114,416,118,342,118,338,114,338,109,310,109,306,105,307,99};
  const int side_src[]={329,115,307,136,306,140,309,144,329,162,333,161,334,152,424,152,426,161,430,162,452,141,451,136,430,115,426,116,424,127,334,127,332,116};
  const int down_src[]={341,159,338,162,337,169,310,168,306,171,307,177,377,207,381,207,451,177,452,172,448,169,420,169,419,162,416,159};
  int16_t up[26],side[34],down[28];
  auto scale=[&](const int* source,int16_t* target,int count){for(int i=0;i<count;++i){target[i*2]=sx(source[i*2]);target[i*2+1]=sy(source[i*2+1]);}};
  scale(up_src,up,13);scale(side_src,side,17);scale(down_src,down,14);
  auto outline=[&](const int16_t* p,int count,uint16_t color){for(int i=0;i<count;++i){const int j=(i+1)%count;canvas_.drawWideLine(p[i*2],p[i*2+1],p[j*2],p[j*2+1],profile::kLargeDisplay?1.5f:1.0f,color);}};
  const auto direction=data_.v1.direction;
  const uint8_t arrow_mask=0xe0;
  const bool display_fresh=data_.v1.display_packets&&millis()-data_.v1.last_display_at<=300;
  const uint8_t image1=data_.v1.display_image1&arrow_mask;
  const uint8_t image2=data_.v1.display_image2&arrow_mask;
  const bool use_images=data_.v1.alert&&display_fresh&&(image1||image2);
  const uint16_t flash_half_cycle_ms=lights_on?500:100; // 1 Hz with lights on, 5 Hz off.
  const uint8_t lit=use_images?(((millis()/flash_half_cycle_ms)&1)?image2:image1):0;
  const bool front=use_images?(lit&0x20):direction==VehicleData::V1Direction::kAhead;
  const bool beside=use_images?(lit&0x40):direction==VehicleData::V1Direction::kBeside;
  const bool behind=use_images?(lit&0x80):direction==VehicleData::V1Direction::kBehind;
  fillPolygonScanline(canvas_,up,13,front?red:0x0000);
  if(!front)outline(up,13,dim_red);
  fillPolygonScanline(canvas_,side,17,beside?red:0x0000);
  if(!beside)outline(side,17,dim_red);
  fillPolygonScanline(canvas_,down,14,behind?red:0x0000);
  if(!behind)outline(down,14,dim_red);
}

void GaugeUi::drawGear() {
  if(style_==2){drawPixelGear();return;}
  const bool alarm = rpmAlarm();
  const bool visible_red = alarm && !((millis() / 125) & 1);
  const int left_w = profile::kLargeDisplay ? 342 : 223;
  const int right_x = left_w + 7;
  const int right_w = kWidth - right_x - 3;
  if(draw_static_){
  canvas_.fillRoundRect(3, 3, left_w, kHeight - 6, 8, kBlack);
  canvas_.drawRoundRect(3, 3, left_w, kHeight - 6, 8, kBorder);
  canvas_.fillRoundRect(right_x, 3, right_w, kHeight - 6, 8,
                        visible_red ? kRed : kBlack);
  canvas_.drawRoundRect(right_x, 3, right_w, kHeight - 6, 8, kBorder);
  }
  if(static_only_)return;

  // The RPM column fills upward; the existing full-card 4 Hz alarm takes priority.
  if(!alarm&&data_.rpm.fresh(millis())){
    const int bh=kHeight-18,fill=int(clamp01(data_.rpm.value/8000.0f)*bh);
    if(fill>0)canvas_.fillRect(right_x+6,kHeight-9-fill,right_w-12,fill,model_.config.bar_color);
  }
  const uint16_t gear_color=model_.config.gear_color?model_.config.gear_color:model_.config.bar_color;
  const String gear=gearText();auto& gear_state=rolling_numbers_[0];gear_state.update(gear,millis());
  canvas_.setClipRect(8,8,left_w-10,kHeight-16);
  drawDotGear(canvas_,gear_state.text,8,8,left_w-10,kHeight-16,gear_color);
  canvas_.clearClipRect();
  canvas_.setTextSize(1);
  canvas_.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas_.setFont(&ui_fonts::medium);
  canvas_.setTextColor(kWhite);
  const int rpm_x = right_x + right_w / 2;
  // Labels overlap the changing fill, so they belong to the dynamic layer.
  canvas_.drawString("RPM", rpm_x, profile::kLargeDisplay ? 48 : 35);
  const String rpm_text=data_.rpm.fresh(millis())?String(data_.rpm.value,0):"--";
  drawRollingText(1,rpm_text,rpm_x,kHeight/2,&ui_fonts::tire,kWhite,
                  right_x+2,56,right_w-4,kHeight-100,lgfx::textdatum_t::middle_center);
  canvas_.setFont(&ui_fonts::medium);
  canvas_.drawString("rpm", rpm_x, profile::kLargeDisplay ? 165 : 124);
}

void GaugeUi::drawGps() {
  const int split = profile::kLargeDisplay ? 340 : 213;
  const int side_x = split + 7;
  const int side_w = kWidth - side_x - 3;
  const int half_h = (kHeight - 10) / 2;
  if(draw_static_){
  if(style_==2){
    canvas_.fillRect(side_x-4,1,1,kHeight-1,0x2127);
    canvas_.fillRect(0,kHeight/2,kWidth,1,0x2127);
  }else{
  canvas_.fillRoundRect(3, 3, split, kHeight - 6, 8, kBlack);
  canvas_.drawRoundRect(3, 3, split, kHeight - 6, 8, kBorder);
  canvas_.fillRoundRect(side_x, 3, side_w, half_h, 8, kBlack);
  canvas_.fillRoundRect(side_x, half_h + 7, side_w, half_h, 8, kBlack);
  canvas_.drawRoundRect(side_x, 3, side_w, half_h, 8, kBorder);
  canvas_.drawRoundRect(side_x, half_h + 7, side_w, half_h, 8, kBorder);
  }
  if(style_==2){
    using namespace pixel_gauge;
    label(canvas_,"LONGITUDE",16,16,20,kWhite);
    label(canvas_,"LATITUDE",16,profile::kLargeDisplay?119:91,20,kWhite);
    const int center=side_x+side_w/2;
    label(canvas_,"VISIBLE",center-labelWidth("VISIBLE",20)/2,14,20,kWhite);
    label(canvas_,"TRACKED",center-labelWidth("TRACKED",20)/2,
          profile::kLargeDisplay?124:96,20,kWhite);
  }else{
    canvas_.setTextColor(kWhite);canvas_.setTextDatum(lgfx::textdatum_t::middle_center);canvas_.setFont(&ui_fonts::label);
    canvas_.drawString("VISIBLE",side_x+side_w/2,profile::kLargeDisplay?24:18);
    canvas_.drawString("TRACKED",side_x+side_w/2,profile::kLargeDisplay?137:103);
  }
  }
  if(static_only_)return;
  if(style_==2){
    using namespace pixel_gauge;
    const bool position_valid=data_.gps_receiving&&millis()-data_.gps_updated_at<15000;
    const String coordinates[]={position_valid&&data_.longitude.length()?data_.longitude:String("--"),
      position_valid&&data_.latitude.length()?data_.latitude:String("--")};
    for(int i=0;i<2;++i){int height=28;while(height>7&&labelWidth(coordinates[i].c_str(),height)>split-24)--height;
      label(canvas_,coordinates[i].c_str(),3+(split-labelWidth(coordinates[i].c_str(),height))/2,
        (i?(profile::kLargeDisplay?169:120):(profile::kLargeDisplay?66:47)),height,kWhite);}
    NumberState visible;visible.text=String(data_.satellites_visible);
    NumberState tracked;tracked.text=String(data_.satellites_tracked);
    const int center=side_x+side_w/2,height=46;
    number(canvas_,visible,center-width(visible.text,height)/2,
           profile::kLargeDisplay?47:35,height,kWhite,millis());
    number(canvas_,tracked,center-width(tracked.text,height)/2,
           profile::kLargeDisplay?158:122,height,kWhite,millis());
    return;
  }
  const bool position_valid=data_.gps_receiving&&millis()-data_.gps_updated_at<15000;
  drawRollingText(0,position_valid&&data_.longitude.length()?data_.longitude:"--",
                  3+split/2,profile::kLargeDisplay?75:57,&ui_fonts::medium,kWhite,
                  5,35,split-4,75,lgfx::textdatum_t::middle_center);
  drawRollingText(1,position_valid&&data_.latitude.length()?data_.latitude:"--",
                  3+split/2,profile::kLargeDisplay?151:119,&ui_fonts::medium,kWhite,
                  5,112,split-4,75,lgfx::textdatum_t::middle_center);
  const int side_center = side_x + side_w / 2;
  drawRollingText(2,String(data_.satellites_visible),side_center,
                  profile::kLargeDisplay?68:51,&ui_fonts::medium,kWhite,
                  side_x+2,35,side_w-4,64,lgfx::textdatum_t::middle_center);
  drawRollingText(3,String(data_.satellites_tracked),side_center,
                  profile::kLargeDisplay?180:138,&ui_fonts::medium,kWhite,
                  side_x+2,145,side_w-4,64,lgfx::textdatum_t::middle_center);
}

void GaugeUi::drawEnvironment() {
  if(style_==2){const uint8_t ids[]={10,11};drawPixelGrid(ids,2);return;}
  const int card_w = (kWidth - 10) / 2;
  const int right_x = card_w + 7;
  if(draw_static_){canvas_.fillRoundRect(3, 3, card_w, kHeight - 6, 8, kBlack);
  canvas_.fillRoundRect(right_x, 3, card_w, kHeight - 6, 8, kBlack);
  canvas_.drawRoundRect(3, 3, card_w, kHeight - 6, 8, kBorder);
  canvas_.drawRoundRect(right_x, 3, card_w, kHeight - 6, 8, kBorder);
  }
  canvas_.setTextColor(kWhite);
  canvas_.setTextDatum(lgfx::textdatum_t::middle_center);
  canvas_.setFont(&ui_fonts::label);
  const int left_center = 3 + card_w / 2;
  const int right_center = right_x + card_w / 2;
  if(draw_static_){canvas_.drawString("HUMIDITY", left_center,
                     profile::kLargeDisplay ? 52 : 38);
  canvas_.drawString("WINDOW TEMP", right_center,
                     profile::kLargeDisplay ? 52 : 38);
  }
  if(static_only_)return;
  const auto* environment_font=profile::kLargeDisplay
      ?static_cast<const lgfx::IFont*>(&ui_fonts::custom64)
      :static_cast<const lgfx::IFont*>(&ui_fonts::tire);
  canvas_.setFont(environment_font);
  const String humidity=data_.humidity_pct.fresh(millis(),90000)?String(data_.humidity_pct.value,1):"--";
  const int humidity_width=canvas_.textWidth(humidity);
  drawRollingText(0,humidity,left_center-8,profile::kLargeDisplay?132:98,
                  environment_font,kWhite,5,72,card_w-4,kHeight-82,
                  lgfx::textdatum_t::middle_center);
  drawUnit("%",left_center-8+humidity_width/2+5,profile::kLargeDisplay?134:100,kBlack);
  drawTemperatureValue(data_.windshield_temp_c, 1, right_center,
                       profile::kLargeDisplay ? 132 : 98, kBlack,
                       profile::kLargeDisplay,1);
}

void GaugeUi::drawTime() {
  if(static_only_)return;
  uint32_t elapsed = data_.clock_sync_at ? (millis() - data_.clock_sync_at) / 1000 : 0;
  uint32_t seconds = data_.hour * 3600UL + data_.minute * 60UL + data_.second + elapsed;
  seconds %= 86400;
  char time[9];
  snprintf(time, sizeof(time), "%02lu:%02lu:%02lu",
           static_cast<unsigned long>(seconds / 3600),
           static_cast<unsigned long>((seconds / 60) % 60),
           static_cast<unsigned long>(seconds % 60));
  if(style_==2){
    using namespace pixel_gauge;
    const String display_time=data_.clock_sync_at?String(time):String("--:--:--");
    auto& clock_state=pixel_numbers_[0];
    clock_state.update(100,display_time,data_.clock_sync_at!=0,seconds*1000,millis());
    int height=84;while(height>20&&width(display_time,height,2)>kWidth-12)--height;
    number(canvas_,clock_state,(kWidth-width(display_time,height,2))/2,
           kHeight/2-height-12,height,kWhite,millis(),2);
    char date_text[16];snprintf(date_text,sizeof(date_text),"%04u-%02u-%02u",data_.year,data_.month,data_.day);
    NumberState date_state;date_state.text=data_.date_sync_at?String(date_text):String("---- -- --");
    const int date_height=36;
    number(canvas_,date_state,(kWidth-width(date_state.text,date_height,2))/2,
           kHeight-55,date_height,kMuted,millis(),2);
    return;
  }
  drawRollingText(0,data_.clock_sync_at?String(time):String("--:--:--"),kWidth/2,
                  profile::kLargeDisplay?85:65,&ui_fonts::clock,kWhite,
                  4,5,kWidth-8,145,lgfx::textdatum_t::middle_center);
  char date[16];
  snprintf(date, sizeof(date), "%04u-%02u-%02u", data_.year, data_.month, data_.day);
  drawRollingText(1,data_.date_sync_at?String(date):String("---- -- --"),kWidth/2,
                  profile::kLargeDisplay?174:137,&ui_fonts::medium,kWhite,
                  4,145,kWidth-8,kHeight-150,lgfx::textdatum_t::middle_center);
}

void GaugeUi::drawSettings() {menu_.draw(canvas_,draw_menu_header_);}
