#pragma once
#include <LovyanGFX.hpp>
#include "gauge_model.hpp"

class SettingsMenu {
 public:
  explicit SettingsMenu(GaugeModel& model): model_(model) {}
  void draw(lgfx::LGFX_Sprite& canvas,bool draw_header=true);
  void navigate(int direction);
  void navigateEncoder(int direction,uint8_t multiplier);
  void confirm();
  void openTrend(){group_=5;root_=5;row_=0;editing_=confirm_action_=false;scroll_y_=scroll_velocity_=0;standalone_trend_=true;}
  bool trendReturnSelected() const {return group_==5&&row_==rows()-1&&!editing_;}
  bool trendExited() const {return standalone_trend_&&group_<0;}
  bool back();
  void tap(int x,int y);
  void drag(int delta_y,bool end);
  void horizontal(int direction);
  bool tick();
  uint32_t viewKey() const {return uint32_t(group_+1)*8u+(editing_?1u:0u)+(confirm_action_?2u:0u);}
  bool partialFrameSafe() const {return group_!=1&&group_!=12&&group_!=14;}
  bool atRoot() const {return group_<0&&!editing_;}
  String debug() const {return String("group=")+group_+" row="+row_+" edit="+editing_;}
 private:
  int rows() const;
  String label(int row) const;
  String value(int row) const;
  void change(int direction);
  void action();
  bool isAction() const;
  bool numericEdit() const;
  bool quickToggle() const;
  void drawSystemStatus(lgfx::LGFX_Sprite& canvas);
  int paletteCount() const;
  void drawPalette(lgfx::LGFX_Sprite& canvas);
  void choosePalette();
  void tapPalette(int x,int y);
  void ensureVisible();
  float maximumScroll() const;
  GaugeModel& model_;
  GaugeConfig draft_;
  int group_=-1,row_=0,root_=0,metric_=0,page_=0,tire_=0,dtc_=0;
  bool editing_=false,confirm_action_=false;
  uint32_t flip_deadline_=0;
  uint8_t previous_flip_=0;
  int palette_cursor_=0;
  float scroll_y_=0,scroll_velocity_=0;
  int detail_drag_=0;
  bool dragging_=false;
  bool standalone_trend_=false;
  uint32_t scroll_tick_at_=0;
};
