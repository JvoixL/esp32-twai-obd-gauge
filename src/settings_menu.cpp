#include "settings_menu.hpp"
#include "color_contrast.hpp"
#include "display_profile.hpp"
#include "ui_fonts.hpp"
#include <algorithm>
#include <cmath>

namespace {
const char* groups[]={"报警设置","Bar 颜色","声音","屏幕亮度","页面设置","曲线记录","运动传感器","胎压信息","故障码","系统","大 Bar / 自定义","编码器","运行状态","Wi-Fi 记录","要显示的页面"};
const char* pageName(uint8_t page){
  if(page<kDataPages)return kPageNames[page];
  static const char* names[]={"油门 / 制动","设置","V1 显示","后雾灯测试","倒车灯测试","前雾灯测试","灯光电流 199D","拨片测试"};
  return page<kPageCount?names[page-kDataPages]:"--";
}
const char* axes[]={"+X","-X","+Y","-Y","+Z","-Z"};
String on(bool v){return v?"开启":"关闭";}
void step(uint8_t& v,int d,int lo,int hi){v=constrain(int(v)+d,lo,hi);}
void step16(uint16_t& v,int d,int lo,int hi){v=constrain(int(v)+d,lo,hi);}
void stepTimeDiv(uint8_t& value,int d){
  static const uint8_t order[]={0,1,7,2,3,4,5,6};
  int position=0;while(position<7&&order[position]!=value)++position;
  value=order[constrain(position+d,0,7)];
}
const uint16_t gear_colors[]={0xFFFF,0x0000,0xF800,0xFD20,0xFFE0,0x07E0,0x07FF,0x001F,0xF81F};
const char* gear_color_names[]={"白色","跟随 Bar","红色","橙色","黄色","绿色","青色","蓝色","品红"};
int gearColorIndex(uint16_t color){for(int i=0;i<9;++i)if(gear_colors[i]==color)return i;return 0;}
}
int SettingsMenu::rows() const {
  static const uint8_t counts[]={9,3,6,4,9,13,14,6,3,9,6};
  return group_<0?15:group_==14?kPageCount:group_==13?5:group_==12?1+VehicleData::kEcuDiagnosticCount:group_==11?3:group_==10?2+4*(editing_?draft_.custom_cells:model_.config.custom_cells):counts[group_];
}
String SettingsMenu::label(int r) const {
  if(group_<0)return groups[r];
  if(group_==14)return pageName(r);
  if(group_==13){const char* names[]={"记录网页热点","热点名称","连接密码","网页地址","数据副本"};return names[r];}
  if(group_==11){const char* names[]={"旋转方向","每格相位","数值快转加速"};return names[r];}
  if(group_==10&&r>=2){const char* fields[]={"数据","量程模式","显示下限","显示上限"};return String("第 ")+String((r-2)/4+1)+" 格 "+fields[(r-2)%4];}
  static const char* alarm[]={"数据项","启用报警","下限","上限","报警声音","报警跳页","解除后返回","返回延迟 (s)","确认当前报警"};
  static const char* color[]={"内置颜色","原车色板序号","读取车辆色板"};
  static const char* sound[]={"操作提示音","按键音时长 (ms)","报警声音","音量","普通音试听","双声试听"};
  static const char* bright[]={"自动亮度","手动 / 备用亮度","最低亮度","最高亮度"};
  static const char* pages[]={"界面样式","默认页面","启动恢复最后页","自动返回默认页","返回等待 (s)","屏幕方向预览","当前方向确认","挡位数字颜色","8BIT 字体颜色"};
  static const char* trend[]={"记录数据项","横轴 Time / Div","纵轴量程模式","纵轴下限","纵轴上限","曲线颜色","曲线粗细","采样间隔","曲线平滑","报警参考线","后台记录","清除曲线","返回"};
  static const char* imu[]={"运动传感器","车辆前向轴","车辆上向轴","静止校准 (3 秒)","当前姿态设为水平","前进方向引导","显示量程","滤波","连续驾驶汇总","汇总间隔 (s)","自动事件","事件阈值 (G)","事件前录 (s)","事件后录 (s)"};
  static const char* tpms[]={"轮位","传感器 ID","品牌代码","数据来源 DID","压力 / 温度","数据状态"};
  static const char* dtc[]={"读取发动机故障码","读取状态","故障列表"};
  static const char* sys[]={"触屏操作","数据来源","V1 低速自动静音","系统诊断","IMU 状态","FRAM 状态","清空驾驶记录","恢复默认设置","固件版本"};
  static const char* custom[]={"显示格数","自定义页 Bar","第 1 格数据","第 2 格数据","第 3 格数据","第 4 格数据"};
  const char* const* list[]={alarm,color,sound,bright,pages,trend,imu,tpms,dtc,sys,custom};return list[group_][r];
}
String SettingsMenu::value(int r) const {
  const auto& c=editing_?draft_:model_.config;const auto& d=model_.data;
  if(group_<0)return ">";
  if(group_==14)return r==kSettingsPage?"固定":"";
  if(group_==13){switch(r){case 0:return d.wifi_online?"已开启 / 选择关闭":"已关闭 / 选择开启";case 1:return d.wifi_online?d.wifi_ssid:"--";case 2:return d.wifi_online?d.wifi_password:"--";case 3:return d.wifi_online?d.wifi_address:"--";default:return d.wifi_notice.length()?d.wifi_notice:"--";}}
  if(group_==11){if(r==0)return c.encoder_reverse?"反向":"正常";if(r==1)return String(c.encoder_phases)+" 相位 / 格";return on(c.encoder_acceleration);}
  if(group_==10){if(r==0)return String(c.custom_cells)+" 格";if(r==1)return c.custom_style?"圆环":"横条";
    const int cell=(r-2)/4,field=(r-2)%4;const auto& m=kMetrics[c.custom_metrics[cell]];
    if(field==0)return m.chinese;if(field==1)return c.custom_range_enabled[cell]?"自定义":"默认";
    return String(field==2?(c.custom_range_enabled[cell]?c.custom_min[cell]:m.minimum):(c.custom_range_enabled[cell]?c.custom_max[cell]:m.maximum),unsigned(m.decimals))+" "+m.unit;
  }
  if(group_==0){const auto& a=c.alarms[metric_];switch(r){case 0:return kMetrics[metric_].chinese;case 1:return kMetrics[metric_].severity?on(a.enabled):String("不适用");case 2:return kMetrics[metric_].low_limit?String(a.low,2):"不适用";case 3:return kMetrics[metric_].high_limit?String(a.high,2):"不适用";case 4:return on(a.sound);case 5:return on(a.jump);case 6:return on(c.alarm_return);case 7:return String(c.alarm_return_seconds);default:return "按下确认";}}
  if(group_==1){if(r==0){char b[12];snprintf(b,sizeof(b),"#%04X",c.bar_color);return b;}if(r==1)return String(c.palette_slot)+" / "+d.palette_count;return d.palette_busy?"读取中":"停车后按下";}
  if(group_==2){if(r==0)return on(c.operation_sound);if(r==1)return String(c.operation_sound_ms);if(r==2)return on(c.alarm_sound);if(r==3)return String(c.volume);return "按下试听";}
  if(group_==3){if(r==0)return on(c.auto_brightness);return String(r==1?c.brightness:r==2?c.brightness_min:c.brightness_max);}
  if(group_==4){switch(r){case 0:return c.style==1?"大 Bar":"8BIT";case 1:return pageName(c.default_page);case 2:return on(c.boot_last);case 3:return on(c.page_return);case 4:return String(c.page_return_seconds);case 5:return c.screen_flip?"180 度":"正常";case 6:return flip_deadline_?String((flip_deadline_-millis()+999)/1000)+" 秒内确认":"无待确认预览";case 7:return gear_color_names[gearColorIndex(c.gear_color)];default:return gear_color_names[gearColorIndex(c.pixel_color)];}}
  if(group_==5){const auto& m=model_.trendSpec(c.trend_metric);switch(r){case 0:return m.chinese;case 1:return String(kTimeDivSeconds[c.time_div])+" s";case 2:return c.trend_range_enabled?"自定义":"默认";case 3:return String(c.trend_range_enabled?c.trend_min:m.minimum,unsigned(m.decimals))+" "+m.unit;case 4:return String(c.trend_range_enabled?c.trend_max:m.maximum,unsigned(m.decimals))+" "+m.unit;case 5:return c.trend_color_index?gear_color_names[c.trend_color_index]:"跟随 Bar";case 6:return String(c.trend_line_width+1)+" px";case 7:return c.record_interval?String(kRecordIntervals[c.record_interval])+" ms":"自动";case 8:return c.smoothing==0?"折线":c.smoothing==1?"平滑":"更平滑";case 9:return on(c.alarm_lines);case 10:return on(c.background_record);case 11:return "再次按下确认";default:return ">";}}
  if(group_==6){switch(r){case 0:return on(c.imu_enabled);case 1:return axes[c.imu_forward];case 2:return axes[c.imu_up];case 3:return c.imu_calibrated?"已校准 / 重新校准":"待校准";case 4:case 5:return "按下启动";case 6:return String(0.5f*(1<<c.g_range),1)+" G";case 7:return c.imu_filter==0?"轻":c.imu_filter==1?"标准":"强";case 8:return on(c.continuous_record);case 9:return String(c.record_seconds);case 10:return on(c.event_enabled);case 11:return String(c.event_g,1);case 12:return String(c.event_before);default:return String(c.event_after);}}
  if(group_==7){const auto& t=d.tires[tire_];char b[24];switch(r){case 0:return String(tire_+1)+" (LF RF LR RR)";case 1:snprintf(b,sizeof(b),"%08lX",(unsigned long)t.sensor_id);return t.present?b:"--";case 2:return t.present?String(t.brand):"--";case 3:snprintf(b,sizeof(b),"%04X",t.source_did);return t.present?b:"--";case 4:return t.pressure_bar.fresh(millis(),90000)?String(t.pressure_bar.value,1)+" bar / "+String(t.temperature_c.value,0)+" C":"--";default:return t.pressure_bar.fresh(millis(),90000)?"在线":"无数据 / 过期";}}
  if(group_==8){if(r==0)return d.dtc_busy?"读取中":"按下读取";if(r==1)return String(d.dtc_completed)+"/3 完成 / "+d.dtc_failed+" 失败";if(!d.dtc_count)return d.dtc_completed==3?"未返回故障码":"--";const auto& v=d.dtcs[std::min(dtc_,int(d.dtc_count)-1)];char b[48];snprintf(b,sizeof(b),"%c%04X %s 7E8 --", "PCBU"[v.code>>14],v.code&0x3FFF,v.status==3?"存储":v.status==7?"待定":"永久");return b;}
  switch(r){case 0:return on(c.touch);case 1:return c.data_source==0?"有线":c.data_source==1?String("蓝牙 BLE · ")+d.obd_link.status:String("Wi-Fi ELM · ")+d.obd_link.status;case 2:return c.v1_low_speed_mute_kph?String(c.v1_low_speed_mute_kph)+" km/h 以下":"关闭";case 3:return String(d.fps,1)+" fps / OK "+d.uds_ok+" TO "+d.uds_timeout;case 4:return d.imu_online?String(d.imu_hz,1)+" Hz / "+String(d.imu_temperature,1)+" C":"离线";case 5:return d.fram_online?String(d.record_count)+" / 1152 条 / 错误 "+d.fram_errors:"离线";case 6:case 7:return "再次按下确认";default:return kFirmwareVersion;}
}
bool SettingsMenu::isAction() const {return (group_==13&&row_==0)||(group_==0&&row_==8)||(group_==1&&row_==2)||(group_==2&&row_>=4)||(group_==4&&(row_==5||row_==6))||(group_==5&&row_==11)||(group_==6&&row_>=3&&row_<=5)||(group_==8&&row_==0)||(group_==9&&(row_==6||row_==7));}
void SettingsMenu::change(int d){
  auto& c=draft_;auto& a=c.alarms[metric_];const auto& m=kMetrics[metric_];
  if(group_==0){switch(row_){case 0:metric_=(metric_+kMetricCount+d)%kMetricCount;break;case 1:a.enabled=!a.enabled;break;case 2:if(m.low_limit)a.low=constrain(a.low+d*m.step,m.minimum,a.high-m.step);break;case 3:if(m.high_limit)a.high=constrain(a.high+d*m.step,a.low+m.step,m.maximum);break;case 4:a.sound=!a.sound;break;case 5:a.jump=!a.jump;break;case 6:c.alarm_return=!c.alarm_return;break;case 7:step16(c.alarm_return_seconds,d,0,600);break;}if(metric_>=13&&metric_<=16&&row_>0&&row_<6)for(int i=13;i<=16;++i)c.alarms[i]=a;}
  if(group_==1){if(row_==0){const uint16_t colors[]={0x147F,0x07E0,0xF800,0xFD20,0xFFFF,0xF81F,0x07FF};int i=0;for(int n=0;n<7;++n)if(c.bar_color==colors[n])i=n;c.bar_color=colors[(i+7+d)%7];c.palette_slot=0;}else if(row_==1&&model_.data.palette_count){step(c.palette_slot,d,1,model_.data.palette_count);c.bar_color=model_.data.palette[c.palette_slot-1];}}
  if(group_==2){if(row_==0)c.operation_sound=!c.operation_sound;if(row_==1)step(c.operation_sound_ms,d,5,100);if(row_==2)c.alarm_sound=!c.alarm_sound;if(row_==3)step(c.volume,d,0,3);}
  if(group_==3){if(row_==0)c.auto_brightness=!c.auto_brightness;if(row_==1)step(c.brightness,d*5,c.brightness_min,c.brightness_max);if(row_==2){step(c.brightness_min,d*5,1,c.brightness_max);c.brightness=std::max(c.brightness,c.brightness_min);}if(row_==3){step(c.brightness_max,d*5,c.brightness_min,255);c.brightness=std::min(c.brightness,c.brightness_max);}}
  if(group_==4){switch(row_){case 0:c.style=c.style==1?2:1;break;case 1:c.default_page=(c.default_page+kDataPages+d)%kDataPages;break;case 2:c.boot_last=!c.boot_last;break;case 3:c.page_return=!c.page_return;break;case 4:step16(c.page_return_seconds,d*5,5,600);break;case 7:c.gear_color=gear_colors[(gearColorIndex(c.gear_color)+9+d)%9];break;case 8:c.pixel_color=gear_colors[(gearColorIndex(c.pixel_color)+9+d)%9];break;}}
  if(group_==5){switch(row_){case 0:c.trend_metric=(c.trend_metric+kTrendMetricCount+d)%kTrendMetricCount;c.trend_range_enabled=0;break;case 1:stepTimeDiv(c.time_div,d);break;case 2:c.trend_range_enabled=!c.trend_range_enabled;if(c.trend_range_enabled){const auto& m=model_.trendSpec(c.trend_metric);c.trend_min=m.minimum;c.trend_max=m.maximum;}break;case 3:case 4:{const auto& m=model_.trendSpec(c.trend_metric);if(!c.trend_range_enabled){c.trend_min=m.minimum;c.trend_max=m.maximum;c.trend_range_enabled=1;}if(row_==3)c.trend_min=constrain(c.trend_min+d*m.step,m.minimum,c.trend_max-m.step);else c.trend_max=constrain(c.trend_max+d*m.step,c.trend_min+m.step,m.maximum);break;}case 5:c.trend_color_index=(c.trend_color_index+9+d)%9;break;case 6:step(c.trend_line_width,d,0,3);break;case 7:step(c.record_interval,d,0,7);break;case 8:step(c.smoothing,d,0,2);break;case 9:c.alarm_lines=!c.alarm_lines;break;case 10:c.background_record=!c.background_record;break;}}
  if(group_==6){switch(row_){case 0:c.imu_enabled=!c.imu_enabled;break;case 1:do{c.imu_forward=(c.imu_forward+6+d)%6;}while(c.imu_forward/2==c.imu_up/2);c.imu_calibrated=0;break;case 2:do{c.imu_up=(c.imu_up+6+d)%6;}while(c.imu_up/2==c.imu_forward/2);c.imu_calibrated=0;break;case 6:step(c.g_range,d,0,3);break;case 7:step(c.imu_filter,d,0,2);break;case 8:c.continuous_record=!c.continuous_record;break;case 9:step(c.record_seconds,d,1,60);break;case 10:c.event_enabled=!c.event_enabled;break;case 11:c.event_g=constrain(c.event_g+d*0.1f,0.1f,3.0f);break;case 12:step(c.event_before,d,0,5);break;case 13:step(c.event_after,d,1,10);break;}}
  if(group_==7&&row_==0)tire_=(tire_+4+d)%4;
  if(group_==8&&row_==2)dtc_=constrain(dtc_+d,0,std::max(0,int(model_.data.dtc_count)-1));
  if(group_==9){if(row_==0)c.touch=!c.touch;else if(row_==1)c.data_source=(c.data_source+3+d)%3;else if(row_==2)step(c.v1_low_speed_mute_kph,d*5,0,100);}
  if(group_==11){if(row_==0)c.encoder_reverse^=1;else if(row_==1)c.encoder_phases=c.encoder_phases==4?2:4;else c.encoder_acceleration^=1;}
  if(group_==10){if(row_==0)step(c.custom_cells,d,2,4);else if(row_==1)c.custom_style^=1;else{
    const int cell=(row_-2)/4,field=(row_-2)%4;
    if(field==0){c.custom_metrics[cell]=(c.custom_metrics[cell]+kMetricCount+d)%kMetricCount;c.custom_range_enabled[cell]=0;}
    else {const auto& m=kMetrics[c.custom_metrics[cell]];
      if(field==1){c.custom_range_enabled[cell]^=1;if(c.custom_range_enabled[cell]){c.custom_min[cell]=m.minimum;c.custom_max[cell]=m.maximum;}}
      else {if(!c.custom_range_enabled[cell]){c.custom_min[cell]=m.minimum;c.custom_max[cell]=m.maximum;c.custom_range_enabled[cell]=1;}
        if(field==2)c.custom_min[cell]=constrain(c.custom_min[cell]+d*m.step,m.minimum,c.custom_max[cell]-m.step);
        else c.custom_max[cell]=constrain(c.custom_max[cell]+d*m.step,c.custom_min[cell]+m.step,m.maximum);
      }
    }
  }}
}
bool SettingsMenu::numericEdit() const {
  return (group_==0&&(row_==2||row_==3||row_==7))||(group_==2&&row_==1)||(group_==3&&row_>0)||(group_==4&&row_==4)||(group_==5&&(row_==3||row_==4))||(group_==6&&(row_==9||row_>=11))||(group_==9&&row_==2)||(group_==10&&row_>=2&&(row_-2)%4>=2);
}
bool SettingsMenu::quickToggle() const {
  if(group_==0)return row_==1||row_==4||row_==5||row_==6;
  if(group_==2)return row_==0||row_==2;
  if(group_==3)return row_==0;
  if(group_==4)return row_==2||row_==3;
  if(group_==5)return row_==2||row_==9||row_==10;
  if(group_==6)return row_==0||row_==8||row_==10;
  if(group_==9)return row_==1;  // Keep touch behind explicit edit/confirm.
  if(group_==10)return row_==1||(row_>=2&&(row_-2)%4==1);
  if(group_==11)return row_==0||row_==1||row_==2;
  return false;
}
void SettingsMenu::navigateEncoder(int d,uint8_t multiplier){
  if(editing_&&!confirm_action_&&numericEdit()&&model_.config.encoder_acceleration)change((d>0?1:-1)*constrain(int(multiplier),1,5));else navigate(d);
}
float SettingsMenu::maximumScroll() const {
  constexpr int kTop=35,kStep=47,kItemHeight=42;
  return std::max(0,rows()*kStep-(kStep-kItemHeight)-(profile::kHeight-kTop));
}
void SettingsMenu::ensureVisible(){
  constexpr int kTop=35,kStep=47,kItemHeight=42;const int view=profile::kHeight-kTop;
  const float top=row_*kStep,bottom=top+kItemHeight;
  if(top<scroll_y_)scroll_y_=top;else if(bottom>scroll_y_+view)scroll_y_=bottom-view;
  scroll_y_=constrain(scroll_y_,0.f,maximumScroll());
}
void SettingsMenu::navigate(int d){
  d=d>0?1:-1;
  if(group_==1){palette_cursor_=constrain(palette_cursor_+d,0,paletteCount()+1);return;}
  if(editing_&&!confirm_action_)change(d);
  else if(!editing_){row_=constrain(row_+d,0,rows()-1);ensureVisible();}
}
void SettingsMenu::action(){
  if(group_==13){
    if(!model_.data.wifi_online&&model_.moving()){
      model_.notice="停车后开启 Wi-Fi 记录";
      return;
    }
    model_.toggle_wifi=true;
  }
  if(group_==0)model_.acknowledge();
  if(group_==1)model_.request_palette=true;
  if(group_==2){model_.sound_test=true;model_.sound_test_double=row_==5;}
  if(group_==4){if(row_==5){if(flip_deadline_)return;previous_flip_=model_.config.screen_flip;model_.screen_preview=true;model_.saved_screen_flip=previous_flip_;model_.config.screen_flip^=1;flip_deadline_=millis()+10000;model_.notice="10 秒内选择方向确认";}else if(flip_deadline_){flip_deadline_=0;model_.screen_preview=false;model_.save();model_.notice="屏幕方向已保存";}}
  if(group_==5)model_.clearHistory();
  if(group_==6){if(row_==3)model_.calibrate_imu=true;if(row_==4)model_.zero_level=true;if(row_==5)model_.calibrate_forward=true;}
  if(group_==8)model_.request_dtc=true;
  if(group_==9){if(row_==6)model_.clear_records=true;if(row_==7){flip_deadline_=0;model_.defaults();model_.save();}}
}
void SettingsMenu::confirm(){
  if(trendReturnSelected()){back();return;}
  if(group_<0){standalone_trend_=false;root_=row_;group_=row_;row_=0;scroll_y_=scroll_velocity_=0;if(group_==1)palette_cursor_=constrain(int(model_.config.palette_slot)-1,0,std::max(0,paletteCount()-1));return;}
  if(group_==14){model_.setPageVisible(row_,!model_.pageEnabled(row_));return;}
  if(group_==12)return;
  if(group_==1){choosePalette();return;}
  const bool readOnly=(group_==10&&row_==1&&model_.config.style==2)||(group_==13&&row_>0)||(group_==7&&row_>0)||(group_==8&&row_==1)||(group_==9&&(row_==3||row_==4||row_==5||row_==8));
  if(readOnly)return;
  if(group_==0&&row_>=1&&row_<=5&&!kMetrics[metric_].severity){model_.notice="此数据项不设报警";return;}
  if(group_==13&&row_==0&&!model_.data.wifi_online&&model_.moving()){
    editing_=confirm_action_=false;
    model_.notice="停车后开启 Wi-Fi 记录";
    return;
  }
  if(!editing_&&quickToggle()){
    draft_=model_.config;change(1);model_.config=draft_;model_.save();return;
  }
  if(!editing_){draft_=model_.config;editing_=true;confirm_action_=isAction();return;}
  if(confirm_action_)action();else{
    if(draft_.imu_forward!=model_.config.imu_forward||draft_.imu_up!=model_.config.imu_up){memset(draft_.gyro_bias,0,sizeof(draft_.gyro_bias));memset(draft_.accel_bias,0,sizeof(draft_.accel_bias));draft_.pitch_zero=draft_.roll_zero=0;}
    const bool changedMetric=draft_.trend_metric!=model_.config.trend_metric;
    // A pending orientation preview is only committed by its dedicated confirmation.
    if(flip_deadline_){draft_.screen_flip=previous_flip_;model_.config=draft_;model_.save();model_.config.screen_flip=previous_flip_^1;}
    else {model_.config=draft_;model_.save();}
    if(changedMetric)model_.clearHistory();
  }
  editing_=confirm_action_=false;
}
bool SettingsMenu::back(){if(editing_){editing_=confirm_action_=false;return false;}if(group_>=0){group_=-1;row_=root_;scroll_y_=scroll_velocity_=0;ensureVisible();return false;}return true;}
void SettingsMenu::tap(int x,int y){
  if(group_==1){tapPalette(x,y);return;}
  if(y<35&&x<90){back();return;}
  if(group_==12)return;
  if(editing_){confirm();return;}
  if(y<35)return;
  const float local=y-35+scroll_y_;const int r=int(local)/47;
  if(r>=0&&r<rows()&&int(local)-r*47<42){row_=r;ensureVisible();confirm();}
}
void SettingsMenu::drag(int delta_y,bool end){
  if(group_==12){detail_drag_+=delta_y;if(end){if(abs(detail_drag_)>35)navigate(detail_drag_<0?1:-1);detail_drag_=0;}return;}
  if(group_==1)return;
  if(end){dragging_=false;scroll_tick_at_=millis();return;}
  dragging_=true;scroll_velocity_=-delta_y*38.f;scroll_y_=constrain(scroll_y_-delta_y,0.f,maximumScroll());scroll_tick_at_=millis();
}
void SettingsMenu::horizontal(int direction){
  if(editing_&&!confirm_action_)change(direction>0?1:-1);
  else if(direction<0)back();
}
bool SettingsMenu::tick(){
  bool changed=false;const uint32_t now=millis();
  if(flip_deadline_&&int32_t(now-flip_deadline_)>=0){model_.config.screen_flip=previous_flip_;model_.screen_preview=false;flip_deadline_=0;editing_=false;model_.notice="方向预览已恢复";changed=true;}
  if(!dragging_&&fabsf(scroll_velocity_)>8.f){
    const uint32_t dt=scroll_tick_at_?std::min<uint32_t>(now-scroll_tick_at_,40):0;scroll_tick_at_=now;
    const float before=scroll_y_;scroll_y_=constrain(scroll_y_+scroll_velocity_*dt/1000.f,0.f,maximumScroll());
    const float decay=powf(0.90f,float(dt)/16.f);scroll_velocity_*=decay;
    if(scroll_y_<=0.f||scroll_y_>=maximumScroll())scroll_velocity_=0;
    changed=fabsf(scroll_y_-before)>.1f;
  }else if(!dragging_)scroll_velocity_=0;
  return changed;
}
void SettingsMenu::draw(lgfx::LGFX_Sprite& s,bool draw_header){
  if(group_==12){drawSystemStatus(s);return;}
  if(group_==1){tick();drawPalette(s);return;}
  tick();const int w=s.width(),h=s.height();constexpr uint16_t background=0x1082;constexpr int kTop=35,kStep=47,kItemHeight=42;
  auto drawRow=[&](int i,int y){const bool selected_row=i==row_;
    const uint16_t color=selected_row?(editing_?0x8300:model_.config.bar_color):0x18C3;
    s.fillRoundRect(7,y,w-18,kItemHeight,7,color);if(selected_row){s.drawRoundRect(7,y,w-18,kItemHeight,7,TFT_WHITE);s.fillRoundRect(11,y+7,5,kItemHeight-14,2,TFT_WHITE);}
    s.setTextColor(textOnRgb565(color),color);s.setFont(&ui_fonts::chinese);s.setTextDatum(lgfx::textdatum_t::middle_left);s.drawString(label(i),22,y+kItemHeight/2);
    if(group_==14&&i!=kSettingsPage){
      const int bx=w-52,by=y+9;s.drawRoundRect(bx,by,24,24,4,TFT_WHITE);
      if(model_.pageEnabled(i)){
        s.drawLine(bx+5,by+12,bx+10,by+17,TFT_WHITE);
        s.drawLine(bx+10,by+17,bx+19,by+6,TFT_WHITE);
      }
    }else{
      s.setTextDatum(lgfx::textdatum_t::middle_right);String text=value(i);const int maxWidth=w/2-14;while(text.length()&&s.textWidth(text)>maxWidth){int cut=text.length()-1;while(cut>0&&(uint8_t(text[cut])&0xC0)==0x80)--cut;text.remove(cut);}s.drawString(text,w-22,y+kItemHeight/2);
    }
  };
  s.fillRect(0,draw_header?0:kTop,w,h-(draw_header?0:kTop),background);
  if(draw_header){s.setTextDatum(lgfx::textdatum_t::top_left);s.setFont(&ui_fonts::chinese);s.setTextColor(TFT_WHITE,background);
  s.drawString(group_<0?"设置":String("‹  ")+groups[group_],10,6);
  s.setTextDatum(lgfx::textdatum_t::top_right);s.setFont(&ui_fonts::caption);s.setTextColor(0xBDF7,background);
  s.drawString(group_==14?String("已选 ")+String(model_.visiblePageCount()-1)+" 页":
    editing_?"左右滑动调节 · 点击保存":"上下拖动 · 点击选择",w-12,9);}
  s.setClipRect(0,kTop,w,h-kTop);const int first=std::max(0,int(scroll_y_)/kStep-1),last=std::min(rows(),int((scroll_y_+h-kTop)/kStep)+2);
  for(int i=first;i<last;++i)drawRow(i,kTop+i*kStep-int(scroll_y_+.5f));
  s.clearClipRect();
  const float maxScroll=maximumScroll();if(maxScroll>0){const int track=h-kTop-10;const int thumb=std::max(25,track*(h-kTop)/(rows()*kStep));const int y=kTop+5+int((track-thumb)*scroll_y_/maxScroll);s.fillRoundRect(w-6,y,3,thumb,2,0xBDF7);}
  s.setTextDatum(lgfx::textdatum_t::top_left);
}

void SettingsMenu::drawSystemStatus(lgfx::LGFX_Sprite& s){
  const auto& d=model_.data;const int w=s.width(),h=s.height();s.fillScreen(TFT_BLACK);
  s.setFont(&ui_fonts::chinese);s.setTextDatum(lgfx::textdatum_t::top_left);s.setTextColor(TFT_WHITE,TFT_BLACK);
  s.drawString(row_==0?"‹  运行状态":String("‹  ECU 诊断 ")+row_+"/"+String(VehicleData::kEcuDiagnosticCount),10,6);
  s.setFont(&ui_fonts::caption);s.setTextDatum(lgfx::textdatum_t::top_right);s.setTextColor(0xBDF7,TFT_BLACK);s.drawString("上下滑动切换",w-12,9);
  s.setFont(&ui_fonts::chinese);s.setTextDatum(lgfx::textdatum_t::top_left);s.setTextColor(TFT_WHITE,TFT_BLACK);
  auto line=[&](int row,const String& text){s.drawString(text,12,38+row*(h-47)/6);};
  if(row_==0){
    line(0,String("IMU ")+(d.imu_online?(model_.config.imu_enabled?"在线":"已关闭"):"离线")+"  "+String(d.imu_hz,0)+" Hz  "+(d.imu_calibrated?"已校准":"未校准"));
    line(1,String("IMU 错误 ")+d.imu_errors+"  FIFO 溢出 "+d.fifo_overruns);
    line(2,String("FRAM ")+(d.fram_online?(d.fram_writes_paused?"在线 / 写入暂停":"在线"):"离线")+"  "+d.record_count+"/1152  错误 "+d.fram_errors);
    line(3,String("内部堆剩余 ")+d.heap_free/1024+" KiB  最低 "+d.heap_min/1024+" KiB");
    line(4,String("最大连续块 ")+d.heap_largest/1024+" KiB  PSRAM "+d.psram_free/1024+"/"+d.psram_total/1024+" KiB");
    line(5,String("绘制 ")+String(d.fps,1)+" fps  静态复用 "+d.static_reuses);
  }else{
    const auto& diagnostic=d.ecu_diagnostics[row_-1];char ids[32];snprintf(ids,sizeof(ids),"请求 %03lX  /  响应 %03lX",(unsigned long)diagnostic.request_id,(unsigned long)diagnostic.response_id);
    line(0,ids);
    line(1,String("请求 ")+diagnostic.requests+"    成功 "+diagnostic.successes);
    line(2,String("超时 ")+diagnostic.timeouts+"    0x21 繁忙 "+diagnostic.busy);
    line(3,String("0x78 等待 ")+diagnostic.pending+"    连续繁忙 "+diagnostic.busy_streak);
    const uint32_t now=millis();const uint32_t remaining=int32_t(diagnostic.backoff_until-now)>0?diagnostic.backoff_until-now:0;
    line(4,String("当前退避 ")+(remaining?String(remaining)+" ms":"无"));
    line(5,String("总计 OK ")+d.uds_ok+"  TO "+d.uds_timeout+"  BUSY "+d.nrc_busy);
  }
}

