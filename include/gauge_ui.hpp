#pragma once

#include <Arduino.h>
#include <LovyanGFX.hpp>

#include "vehicle_data.hpp"
#include "display_profile.hpp"
#include "gauge_model.hpp"
#include "drive_recorder.hpp"
#include "settings_menu.hpp"
#include "pixel_gauge.hpp"
#include "pixel_layout.hpp"

class GaugeCanvas : public lgfx::LGFX_Sprite {
 public:
  explicit GaugeCanvas(lgfx::LGFX_Device* display):lgfx::LGFX_Sprite(display){}
  void smoothSegment(float x0,float y0,float x1,float y1,float radius,uint16_t color){
    draw_wedgeline(x0,y0,x1,y1,radius,radius,lgfx::color888(((color>>11)&31)*255/31,((color>>5)&63)*255/63,(color&31)*255/31));
  }
};

class GaugeUi {
 public:
  GaugeUi(lgfx::LGFX_Device& display, GaugeModel& model, DriveRecorder& recorder);
  void back();
  void setPage(uint8_t page);
  void tick();

  bool begin();
  void nextPage();
  void previousPage();
  void navigate(int8_t direction);
  void navigateEncoder(int8_t direction,uint8_t multiplier);
  void confirm();
  void touchTap(int16_t x, int16_t y);
  void touchDrag(int16_t delta_y,bool end);
  void touchSwipe(int8_t direction);
  void activateV1();
  bool consumeV1ActivateRequest();
  bool consumeV1ExitRequest();
  bool v1Active() const{return data_.v1.active;}
  void setV1Takeover(bool active){if(v1_takeover_!=active){v1_takeover_=active;dirty_=true;static_valid_=false;}}
  bool v1Takeover() const{return v1_takeover_;}
  void toggleStyle();
  void setStyle(uint8_t style);
  uint8_t style() const { return style_; }
  void setTouchEnabled(bool enabled);
  bool touchEnabled() const { return touch_enabled_; }
  bool consumeSettingsChanged();
  bool settingsOpen() const { return settings_open_; }
  uint8_t v1FlashHz() const {return v1_lights_on_?1:5;}
  bool canBatchPageNavigation() const {
    return !v1_takeover_&&!settings_open_&&
      !(isLampTestPage(current_page_)&&lamp_control_mode_)&&
      !(current_page_==13&&recorder_open_);
  }
  String menuDebug() const {return menu_.debug();}
  void render(bool force = false);
  uint8_t currentPage() const { return current_page_; }
  bool speedAlarm() const;
  bool rpmAlarm() const;
  bool boostAlarm() const;

 private:
  struct MetricView {
    const char* label;
    const char* unit;
    const LiveValue* source;
    float scale_min;
    float scale_max;
    float alarm_low;
    float alarm_high;
    uint8_t decimals;
    bool critical;
  };

  void drawStandard(const MetricView& top, const MetricView& bottom);
  void drawLargeBar(const MetricView& metric, int card_y);
  void drawPixelGrid(const uint8_t* metrics, int count, bool custom = false);
  void drawPixelPedals();
  void drawPixelCell(int slot, const MetricView& metric, int id, const pixel_gauge::Cell& cell);
  void drawPixelRpm(int slot, const LiveValue& live, float minimum,float maximum,const pixel_gauge::Rect& bar);
  void drawPixelBar(const MetricView& metric,int id,const pixel_gauge::Rect& bar,
                    bool valid,uint16_t color,float display_value);
  void drawPixelGear();
  void drawPixelGearDots(const String& text,int x,int y,int w,int h,uint16_t color);
  pixel_gauge::NumberState pixel_numbers_[4];
  pixel_gauge::RpmState pixel_rpm_[4];
  struct BarMotion {
    float from=0,target=0;
    uint32_t started=0;
    uintptr_t key=0;
    bool initialized=false;
    void reset(){initialized=false;}
    float update(uintptr_t identity,float next,bool valid,uint32_t now){
      if(!valid){reset();return 0;}
      if(!initialized||key!=identity){from=target=next;started=now;key=identity;initialized=true;return next;}
      const float progress=constrain(float(uint32_t(now-started))/100.f,0.f,1.f);
      const float current=from+(target-from)*progress;
      if(next!=target){from=current;target=next;started=now;return current;}
      return current;
    }
  };
  BarMotion large_bars_[2],custom_bars_[4],pixel_bars_[4],pixel_rpm_bars_[4];
  struct RollingTextState {
    String text,old;
    uint32_t started=0;
    bool initialized=false,rolling=false;
    void reset(){text=old=String();started=0;initialized=rolling=false;}
    void update(const String& next,uint32_t now){
      text=old=next;started=now;initialized=true;rolling=false;
    }
  };
  RollingTextState rolling_numbers_[8];
  uint32_t pixel_layout_key_=0;
  void drawBoostStatus(const MetricView& metric,int y);
  void drawTpms();
  void drawGear();
  void drawGps();
  void drawEnvironment();
  void drawTime();
  void drawSettings();
  void drawCustom();
  void drawPedals();
  void drawV1();
  void drawLampTest();
  void drawLampCurrent();
  void drawPaddleTest();
  void drawTrend();
  void drawMotion();
  void drawRecorder();
  void drawPageProgress();
  void refreshRecorder();
  void userInput();
  void activateSetting();
  void adjustLampTiming(uint8_t group,uint8_t parameter,int8_t direction,uint8_t multiplier=1);
  void saveLampTiming(bool immediate=false);
  void queueLampToggle(uint8_t group);
  void drawValue(const MetricView& metric, int x, int y, bool large,
                 uint16_t color = 0xFFFF, int fill_edge = -1,
                 uint16_t fill_color = 0);
  void drawUnit(const char* unit, int x, int y, uint16_t background,
                uint16_t color = 0xFFFF);
  void drawTemperatureValue(const LiveValue& value, int decimals, int x,
                            int y, uint16_t background, bool large = false,
                            uint8_t animation_slot = 0);
  void drawRollingText(uint8_t slot,const String& text,int x,int y,
                       const lgfx::IFont* font,uint16_t color,
                       int clip_x,int clip_y,int clip_w,int clip_h,
                       lgfx::textdatum_t datum=lgfx::textdatum_t::middle_center);
  bool alarmed(const MetricView& metric) const;
  uint16_t accentFor(const MetricView& metric) const;
  String valueText(const MetricView& metric) const;
  String gearText() const;

  lgfx::LGFX_Device& display_;
  GaugeCanvas canvas_;
  lgfx::LGFX_Sprite static_canvas_;
  bool draw_static_=true,static_only_=false,static_valid_=false;
  bool draw_menu_header_=true;
  uint32_t static_key_=0;
  uint32_t last_menu_view_key_=0xffffffffu;
  bool static_cache_enabled_=true;
  VehicleData& data_;
  GaugeModel& model_;
  DriveRecorder& recorder_;
  SettingsMenu menu_;
  uint8_t recorder_tab_=0,event_slot_=0;
  uint32_t history_back_=0,last_input_=0,page_changed_=0,return_at_=0;
  int alarm_metric_=-1;
  uint8_t prior_page_=0;
  bool recorder_open_=false,history_valid_=false,event_valid_=false;
  DriveRecord history_record_={};
  PedalRecord history_pedal_={};

  float motion_peak_g_=0;
  uint32_t motion_peak_at_=0;
  uint16_t motion_display_hz_=0;
  uint32_t motion_display_hz_at_=0;
  uint8_t current_page_ = 0;
  uint8_t style_ = 1;
  uint8_t settings_selection_ = 0;
  bool settings_open_ = false;
  bool touch_enabled_ = true;
  bool settings_changed_ = false;
  bool lamp_control_mode_=false,lamp_editing_=false;
  uint8_t lamp_selection_=0;
  uint32_t lamp_save_at_=0;
  bool v1_activate_requested_=false,v1_exit_requested_=false,v1_takeover_=false;
  uint32_t v1_light_sample_at_=0;
  uint8_t v1_light_candidate_count_=0;
  bool v1_lights_on_=false,v1_light_candidate_=false;
  mutable bool boost_alarm_state_ = false;
  bool dirty_ = true;
  bool page_frame_pending_ = false;
  uint32_t last_render_at_ = 0;
};
