#include "gauge_model.hpp"
#include <cmath>
#include <cstring>
#include <algorithm>

// Alarm policy and physical scales stay fixed; only validated thresholds are editable.
const MetricSpec kMetrics[kMetricCount] = {
 {"COOLANT","冷却液温度","C",-40,140,-40,115,1,3,0,0,2,false,true,45000},
 {"OIL TEMP","机油温度","C",-40,160,-40,135,1,3,0,1,1,false,true,45000},
 {"GEN LOAD","发电机负载","%",0,100,0,100,1,3,2,0,0,false,false,20000},
 {"RPM","发动机转速","rpm",0,8000,0,4500,100,200,6,0,2,false,true,5000},
 {"SPEED","车速","km/h",0,260,0,120,1,3,3,0,1,false,true,5000},
 {"BATTERY","电池电压","V",9,16,11.5,15,0.1,0.2,1,2,1,true,true,15000},
 {"CURRENT","电池电流","A",-80,80,-70,70,1,3,1,1,1,true,true,15000},
 {"BAT TEMP","电池温度","C",-40,100,-40,80,1,3,2,0,1,false,true,45000},
 {"BOOST ABS","绝对增压","bar",0,4,0,4,0.05,0.05,9,2,0,false,false,8000},
 {"INTAKE TEMP","进气温度","C",-40,100,-40,80,1,3,9,0,1,false,true,45000},
 {"HUMIDITY","车内湿度","%",0,100,0,100,1,2,8,0,0,false,false,90000},
 {"WINDSHIELD","挡风玻璃温度","C",-40,100,-40,100,1,2,8,1,0,false,false,90000},
 {"DIAG LOAD","诊断总线负载","%",0,25,0,25,1,1,3,1,0,false,false,2500},
 {"LF PRESSURE","左前胎压","bar",0,5,2.3,2.9,0.1,0.1,5,1,1,true,true,90000},
 {"RF PRESSURE","右前胎压","bar",0,5,2.3,2.9,0.1,0.1,5,1,1,true,true,90000},
 {"LR PRESSURE","左后胎压","bar",0,5,2.3,2.9,0.1,0.1,5,1,1,true,true,90000},
 {"RR PRESSURE","右后胎压","bar",0,5,2.3,2.9,0.1,0.1,5,1,1,true,true,90000},
 {"LF TEMP","左前胎温","C",-40,120,-40,120,1,2,5,0,0,false,false,90000},
 {"RF TEMP","右前胎温","C",-40,120,-40,120,1,2,5,0,0,false,false,90000},
 {"LR TEMP","左后胎温","C",-40,120,-40,120,1,2,5,0,0,false,false,90000},
 {"RR TEMP","右后胎温","C",-40,120,-40,120,1,2,5,0,0,false,false,90000},
 {"BOOST ABS","绝对增压","bar",0,4,0,4,0.05,0.05,9,2,0,false,false,8000},
 {"TORQUE","发动机扭矩","Nm",0,500,0,500,5,10,14,1,0,false,false,15000},
};
const MetricSpec kTrendExtraMetrics[kTrendMetricCount-kMetricCount] = {
 {"BOOST REL","相对增压","bar",-1,3,-1,3,0.05,0.05,9,2,0,false,false,8000},
 {"PEDAL","油门行程","%",0,100,0,100,1,1,kPedalPage,0,0,false,false,5000},
 {"PEDAL 1","油门通道一","%",0,100,0,100,1,1,kPedalPage,0,0,false,false,5000},
 {"PEDAL 2","油门通道二","%",0,100,0,100,1,1,kPedalPage,0,0,false,false,5000},
 {"BRAKE","制动压力","bar",0,200,0,200,1,1,kPedalPage,1,0,false,false,5000},
 {"AMBIENT","环境气压","bar",0,2,0,2,0.01,0.01,9,2,0,false,false,45000},
 {"LONG G","纵向 G 值","G",-3,3,-3,3,0.1,0.1,12,2,0,false,false,1000},
 {"LAT G","横向 G 值","G",-3,3,-3,3,0.1,0.1,12,2,0,false,false,1000},
 {"VERT G","垂直 G 值","G",-3,3,-3,3,0.1,0.1,12,2,0,false,false,1000},
};
const char* const kPageNames[kDataPages] = {"水温 / 油温","电压 / 电流","负载 / 电池温度","车速 / 诊断负载","车速 / 水温","四轮胎压","挡位 / 转速","GPS","车内环境","增压 / 进气","时钟","曲线记录","G值 / 水平仪","驾驶记录仪","扭矩 / 转速","自定义仪表"};
// Preserve saved indices 0-6; the new choice uses index 7.
const uint16_t kTimeDivSeconds[8] = {5,10,30,60,120,300,600,20};
const uint32_t kRecordIntervals[8] = {0,100,500,1000,5000,10000,30000,60000};

namespace {
struct PaletteCache {uint32_t magic;uint8_t count,reserved[3];uint16_t colors[30];uint32_t hash;};
uint32_t paletteHash(const PaletteCache& p){uint32_t h=2166136261u;const uint8_t* b=(const uint8_t*)&p;for(size_t i=0;i<offsetof(PaletteCache,hash);++i)h=(h^b[i])*16777619u;return h;}
}
static uint32_t checksum(const GaugeConfig& c) {
  uint32_t hash = 2166136261u;
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&c);
  for (size_t i = 0; i < offsetof(GaugeConfig, checksum); ++i) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}

void GaugeModel::defaults() {
  screen_preview=false;
  config = GaugeConfig{};
  visible_pages_=(uint32_t(1)<<kPageCount)-1;
  lamp_current_hz=1;
  for(uint8_t i=0;i<VehicleData::kLampTestModeCount;++i){data.lamp_timing[i].on_ms=config.lamp_on_ms[i];data.lamp_timing[i].return_ms=config.lamp_return_ms[i];}
  for (uint8_t i=0; i<kMetricCount; ++i) {
    const auto& m=kMetrics[i];
    config.alarms[i] = {m.low,m.high,uint8_t(m.severity>0),1,uint8_t(i==0 || i==1 || i==5 || (i>=13 && i<=16))};
    alarms[i] = AlarmState{};
  }
  clearHistory();
}

void GaugeModel::begin() {
  // 80 minutes at 100 ms fits in the board's PSRAM; use a bounded fallback.
  sample_capacity_=48001;
  samples_=static_cast<TrendSample*>(ps_calloc(sample_capacity_,sizeof(TrendSample)));
  if(!samples_){sample_capacity_=4096;samples_=static_cast<TrendSample*>(calloc(sample_capacity_,sizeof(TrendSample)));}
  if(!samples_)sample_capacity_=0;
  preferences_.begin("obd-gauge", false);
  defaults();
  lamp_current_hz=preferences_.getUChar("lamp-hz",1);
  if(lamp_current_hz!=1&&lamp_current_hz!=5&&lamp_current_hz!=10)lamp_current_hz=1;
  saved_lamp_current_hz_=lamp_current_hz;
  PaletteCache palette={};
  if(preferences_.getBytesLength("palette-v3")==sizeof(palette)&&preferences_.getBytes("palette-v3",&palette,sizeof(palette))==sizeof(palette)&&palette.magic==0x334C4150&&(palette.count==10||palette.count==30)&&palette.hash==paletteHash(palette)){data.palette_count=palette.count;memcpy(data.palette,palette.colors,sizeof(data.palette));}
  GaugeConfig loaded{};
  bool valid = preferences_.getBytesLength("config-v14") == sizeof(loaded) &&
      preferences_.getBytes("config-v14", &loaded, sizeof(loaded)) == sizeof(loaded) &&
      loaded.schema == 14 && loaded.checksum == checksum(loaded);
  bool migrated=false;
  if(!valid && preferences_.getBytesLength("config-v13")==sizeof(loaded) &&
      preferences_.getBytes("config-v13", &loaded, sizeof(loaded))==sizeof(loaded) &&
      loaded.schema==13 && loaded.checksum==checksum(loaded)){
    // Keep the v13 record intact for older firmware.
    loaded.schema=14;valid=migrated=true;
  }
  if(!valid && preferences_.getBytesLength("config-v12")==sizeof(loaded) &&
      preferences_.getBytes("config-v12",&loaded,sizeof(loaded))==sizeof(loaded) &&
      loaded.schema==12 && loaded.checksum==checksum(loaded)){
    // V12 retained 24 ms in storage while playing 8 ms clicks.
    if(loaded.operation_sound_ms==24)loaded.operation_sound_ms=8;
    loaded.schema=14;valid=migrated=true;
  }
  if(!valid){
    constexpr size_t prefix=offsetof(GaugeConfig,trend_range_enabled);
    uint8_t legacy[prefix+4]={};uint32_t schema=0,stored=0,hash=2166136261u;
    if(preferences_.getBytesLength("config-v11")==sizeof(legacy)&&
       preferences_.getBytes("config-v11",legacy,sizeof(legacy))==sizeof(legacy)){
      memcpy(&schema,legacy,4);memcpy(&stored,legacy+prefix,4);
      for(size_t i=0;i<prefix;++i)hash=(hash^legacy[i])*16777619u;
      if(schema==11&&stored==hash){loaded=GaugeConfig{};memcpy(&loaded,legacy,prefix);loaded.schema=14;valid=migrated=true;}
    }
  }
  if(!valid){
    // V10 ended exactly where V11 adds the operation-click duration. Validate
    // the old checksum before copying the prefix and retaining the 8 ms default.
    constexpr size_t prefix=offsetof(GaugeConfig,operation_sound_ms);
    uint8_t legacy[prefix+4]={};uint32_t schema=0,stored=0,hash=2166136261u;
    if(preferences_.getBytesLength("config-v10")==sizeof(legacy)&&
       preferences_.getBytes("config-v10",legacy,sizeof(legacy))==sizeof(legacy)){
      memcpy(&schema,legacy,4);memcpy(&stored,legacy+prefix,4);
      for(size_t i=0;i<prefix;++i)hash=(hash^legacy[i])*16777619u;
      if(schema==10&&stored==hash){
        loaded=GaugeConfig{};memcpy(&loaded,legacy,prefix);loaded.schema=14;
        valid=migrated=true;
      }
    }
  }
  if(!valid){
    // V7-V9 ended where V10 adds persistent lamp timings. Validate each old
    // prefix with its original checksum, then retain the new timing defaults.
    constexpr size_t prefix=offsetof(GaugeConfig,lamp_on_ms);
    for(uint8_t version=9;version>=7&&!valid;--version){
      uint8_t legacy[prefix+4]={};uint32_t schema=0,stored=0,hash=2166136261u;
      char key[12];snprintf(key,sizeof(key),"config-v%u",version);
      if(preferences_.getBytesLength(key)!=sizeof(legacy)||preferences_.getBytes(key,legacy,sizeof(legacy))!=sizeof(legacy))continue;
      memcpy(&schema,legacy,4);memcpy(&stored,legacy+prefix,4);
      for(size_t i=0;i<prefix;++i)hash=(hash^legacy[i])*16777619u;
      if(schema==version&&stored==hash){
        loaded=GaugeConfig{};memcpy(&loaded,legacy,prefix);loaded.schema=14;
        if(version<9)loaded.v1_low_speed_mute_kph=30;
        if(version<8)loaded.data_source=0;
        valid=migrated=true;
      }
    }
  }
  if(!valid){
    constexpr size_t prefix=offsetof(GaugeConfig,pixel_color);
    uint8_t legacy[prefix+4]={};uint32_t schema=0,stored=0,hash=2166136261u;
    if(preferences_.getBytesLength("config-v6")==sizeof(legacy)&&preferences_.getBytes("config-v6",legacy,sizeof(legacy))==sizeof(legacy)){
      memcpy(&schema,legacy,4);memcpy(&stored,legacy+prefix,4);
      for(size_t i=0;i<prefix;++i)hash=(hash^legacy[i])*16777619u;
      if(schema==6&&stored==hash){memcpy(&loaded,legacy,prefix);loaded.schema=14;valid=migrated=true;}
    }
  }
  if(!valid){
    // V5 ends where the new independent gear color begins.
    constexpr size_t prefix=offsetof(GaugeConfig,gear_color);
    uint8_t legacy[prefix+4]={};uint32_t schema=0,stored=0,hash=2166136261u;
    if(preferences_.getBytesLength("config-v5")==sizeof(legacy)&&preferences_.getBytes("config-v5",legacy,sizeof(legacy))==sizeof(legacy)){
      memcpy(&schema,legacy,4);memcpy(&stored,legacy+prefix,4);
      for(size_t i=0;i<prefix;++i)hash=(hash^legacy[i])*16777619u;
      if(schema==5&&stored==hash){loaded=GaugeConfig{};memcpy(&loaded,legacy,prefix);loaded.schema=14;valid=migrated=true;}
    }
  }
  if(!valid){
    constexpr size_t prefix=offsetof(GaugeConfig,encoder_reverse);
    uint8_t legacy[prefix+4]={};uint32_t schema=0,stored=0,hash=2166136261u;
    if(preferences_.getBytesLength("config-v4")==sizeof(legacy)&&preferences_.getBytes("config-v4",legacy,sizeof(legacy))==sizeof(legacy)){
      memcpy(&schema,legacy,4);memcpy(&stored,legacy+prefix,4);
      for(size_t i=0;i<prefix;++i)hash=(hash^legacy[i])*16777619u;
      if(schema==4&&stored==hash){loaded=GaugeConfig{};memcpy(&loaded,legacy,prefix);loaded.schema=14;valid=migrated=true;}
    }
  }
  if(!valid){
    // V3 ends with its checksum at exactly the new custom configuration offset.
    // Read the old key without overwriting it, preserving downgrade compatibility.
    constexpr size_t prefix=offsetof(GaugeConfig,custom_cells);
    uint8_t legacy[prefix+sizeof(uint32_t)]={};uint32_t oldSchema=0,storedHash=0,hash=2166136261u;
    if(preferences_.getBytesLength("config-v3")==sizeof(legacy)&&preferences_.getBytes("config-v3",legacy,sizeof(legacy))==sizeof(legacy)){
      memcpy(&oldSchema,legacy,4);memcpy(&storedHash,legacy+prefix,4);
      for(size_t i=0;i<prefix;++i)hash=(hash^legacy[i])*16777619u;
      if(oldSchema==3&&hash==storedHash){
        loaded=GaugeConfig{};memcpy(&loaded,legacy,prefix);loaded.schema=14;
        loaded.enabled_pages|=uint16_t(1u<<kCustomPage);valid=migrated=true;
      }
    }
  }
  // A previous v14 build had one extra page. Preserve the rest of a
  // checksummed configuration, including calibration and the selected link.
  constexpr uint8_t legacyPage = 24;
  const bool restoreDefault = valid && !migrated && loaded.last_page == legacyPage;
  if (restoreDefault) loaded.last_page = loaded.default_page;
  if (valid) {
    valid = loaded.custom_cells>=2&&loaded.custom_cells<=4&&loaded.custom_style<=1&&loaded.style>=1 && loaded.style<=2 && loaded.touch<=1 && loaded.volume<=3 &&
      loaded.operation_sound<=1 && loaded.alarm_sound<=1 && loaded.operation_sound_ms>=5 &&
      loaded.operation_sound_ms<=100 && loaded.auto_brightness<=1 &&
      loaded.brightness_min>0 && loaded.brightness_min<=loaded.brightness && loaded.brightness<=loaded.brightness_max &&
      loaded.default_page<kDataPages && loaded.last_page<kPageCount && loaded.boot_last<=1 && loaded.page_return<=1 &&
      loaded.alarm_return<=1 && loaded.alarm_return_seconds<=600 && loaded.page_return_seconds>=5 && loaded.page_return_seconds<=600 &&
      loaded.trend_metric<kTrendMetricCount && loaded.time_div<8 && loaded.record_interval<8 && loaded.smoothing<3 &&
      loaded.trend_range_enabled<=1 && loaded.trend_line_width<4 && loaded.trend_color_index<9 &&
      loaded.alarm_lines<=1 && loaded.background_record<=1 && loaded.palette_slot<=30 &&
      loaded.enabled_pages && !(loaded.enabled_pages & ~((1<<kDataPages)-1)) &&
      loaded.screen_flip<=1 && loaded.imu_enabled<=1 && loaded.imu_forward<6 && loaded.imu_up<6 &&
      loaded.imu_forward/2!=loaded.imu_up/2 && loaded.imu_calibrated<=1 && loaded.g_range<4 && loaded.imu_filter<3 &&
      loaded.continuous_record<=1 && loaded.record_seconds>=1 && loaded.record_seconds<=60 && loaded.event_enabled<=1 &&
      loaded.event_before<=5 && loaded.event_after>=1 && loaded.event_after<=10 &&
      std::isfinite(loaded.event_g) && loaded.event_g>=0.1f && loaded.event_g<=3 &&
      std::isfinite(loaded.pitch_zero) && std::isfinite(loaded.roll_zero) && loaded.data_source<=2 && loaded.v1_low_speed_mute_kph<=100;
    valid=valid&&loaded.encoder_reverse<=1&&(loaded.encoder_phases==2||loaded.encoder_phases==4)&&loaded.encoder_acceleration<=1;
    for(int i=0;i<4&&valid;++i){
      valid=loaded.custom_metrics[i]<kMetricCount&&loaded.custom_range_enabled[i]<=1;
      if(valid&&loaded.custom_range_enabled[i]){const auto& m=kMetrics[loaded.custom_metrics[i]];
        valid=std::isfinite(loaded.custom_min[i])&&std::isfinite(loaded.custom_max[i])&&loaded.custom_min[i]>=m.minimum&&loaded.custom_max[i]<=m.maximum&&loaded.custom_max[i]-loaded.custom_min[i]>=m.step*.99f;
      }
    }
    if(valid&&loaded.trend_range_enabled){const auto& m=loaded.trend_metric<kMetricCount?kMetrics[loaded.trend_metric]:kTrendExtraMetrics[loaded.trend_metric-kMetricCount];valid=std::isfinite(loaded.trend_min)&&std::isfinite(loaded.trend_max)&&loaded.trend_min>=m.minimum&&loaded.trend_max<=m.maximum&&loaded.trend_max-loaded.trend_min>=m.step*.99f;}
    for(int a=0;a<3 && valid;++a) valid=std::isfinite(loaded.gyro_bias[a]) && fabs(loaded.gyro_bias[a])<20 && std::isfinite(loaded.accel_bias[a]) && fabs(loaded.accel_bias[a])<0.3f;
    for(uint8_t i=0;i<VehicleData::kLampTestModeCount&&valid;++i)
      valid=loaded.lamp_on_ms[i]>=1&&loaded.lamp_on_ms[i]<=5000&&loaded.lamp_return_ms[i]>=1&&loaded.lamp_return_ms[i]<=5000;
    for (uint8_t i=0; i<kMetricCount && valid; ++i) {
      const auto& a=loaded.alarms[i]; const auto& m=kMetrics[i];
      valid=std::isfinite(a.low) && std::isfinite(a.high) && a.low>=m.minimum && a.high<=m.maximum &&
        a.low<a.high && a.enabled<=1 && a.sound<=1 && a.jump<=1;
    }
  }
  if (valid) config=loaded;
  else { // Migrate the old prototype's style. Re-enable touch once on this upgrade.
    config.style=preferences_.getUChar("ui-style",1)==2 ? 2 : 1;
    config.touch=1;
  }
  const uint32_t allowed=(uint32_t(1)<<kPageCount)-1;
  uint32_t stored_pages=0;
  constexpr uint32_t legacyBit = uint32_t(1) << legacyPage;
  constexpr uint32_t settingsBit = uint32_t(1) << kSettingsPage;
  const bool page_list_valid=preferences_.getBytesLength("page-list-v1")==sizeof(stored_pages)&&
     preferences_.getBytes("page-list-v1",&stored_pages,sizeof(stored_pages))==sizeof(stored_pages)&&
     (stored_pages&~(allowed|legacyBit))==0&&(stored_pages&~settingsBit)!=0;
  if(page_list_valid){
    visible_pages_=(stored_pages&allowed)|settingsBit;
    if(visible_pages_==settingsBit)visible_pages_|=uint32_t(1)<<config.default_page;
  }else{
    visible_pages_=(allowed&~((uint32_t(1)<<kDataPages)-1))|config.enabled_pages;
  }
  for(uint8_t i=0;i<VehicleData::kLampTestModeCount;++i){data.lamp_timing[i].on_ms=config.lamp_on_ms[i];data.lamp_timing[i].return_ms=config.lamp_return_ms[i];}
  saved_=GaugeConfig{}; saved_.schema=0;
  saved_visible_pages_=page_list_valid?stored_pages:0;
  if(valid&&restoreDefault)config.last_page=validPage(config.default_page);
  if(restoreDefault||(page_list_valid&&visible_pages_!=stored_pages))migrated=true;
  if (valid&&!migrated) saved_=config; else save();
}

bool GaugeModel::save() {
  if(visible_pages_!=saved_visible_pages_){
    if(preferences_.putBytes("page-list-v1",&visible_pages_,sizeof(visible_pages_))!=sizeof(visible_pages_)){
      notice="页面选择保存失败";return false;
    }
    saved_visible_pages_=visible_pages_;
  }
  if(lamp_current_hz!=saved_lamp_current_hz_){
    if(preferences_.putUChar("lamp-hz",lamp_current_hz)!=1){notice="设置保存失败";return false;}
    saved_lamp_current_hz_=lamp_current_hz;
  }
  config.checksum=checksum(config);
  GaugeConfig committed=config;
  if(screen_preview){committed.screen_flip=saved_screen_flip;committed.checksum=checksum(committed);}
  if (!memcmp(&committed,&saved_,sizeof(committed))) return true;
  if (preferences_.putBytes("config-v14",&committed,sizeof(committed))!=sizeof(committed)) { notice="设置保存失败"; return false; }
  saved_=committed; return true;
}

LiveValue GaugeModel::value(uint8_t i) const {
  const LiveValue* basic[]={&data.coolant_c,&data.oil_c,&data.generator_load_pct,&data.rpm,&data.speed_kph,
    &data.battery_v,&data.battery_a,&data.battery_temp_c,&data.boost_bar_abs,&data.intake_temp_c,&data.humidity_pct,&data.windshield_temp_c};
  if(i<12) return *basic[i];
  if(i==12) { LiveValue v; if(data.can_online) v.set(data.diag_load_pct,data.load_updated_at); return v; }
  if(i<17) return data.tires[i-13].pressure_bar;
  if(i<21) return data.tires[i-17].temperature_c;
  return i==21 ? data.boost_bar_abs : data.torque_nm;
}
LiveValue GaugeModel::trendValue(uint8_t i) const {
  if(i<kMetricCount)return value(i);
  const LiveValue* extra[]={&data.boost_bar_gauge,&data.pedal_travel_pct,&data.pedal_position_pct,&data.pedal_position2_pct,&data.brake_pressure_bar,&data.ambient_pressure_bar_abs};
  if(i<29)return *extra[i-kMetricCount];
  LiveValue v;if(i<kTrendMetricCount&&data.imu_valid&&!data.imu_interference){const float values[]={data.longitudinal_g,data.lateral_g,data.vertical_g};v.set(values[i-29],data.imu_updated_at);}return v;
}

int GaugeModel::metricFor(const LiveValue* v) const {
  const LiveValue* basic[]={&data.coolant_c,&data.oil_c,&data.generator_load_pct,&data.rpm,&data.speed_kph,
    &data.battery_v,&data.battery_a,&data.battery_temp_c,&data.boost_bar_abs,&data.intake_temp_c,&data.humidity_pct,&data.windshield_temp_c};
  for(int i=0;i<12;++i) if(v==basic[i]) return i;
  if(v==&data.boost_bar_gauge) return 21;
  if(v==&data.torque_nm) return 22;
  return -1;
}

void GaugeModel::clearHistory() { head_=count_=0; last_record_=last_source_=0; recording_=false; }
uint32_t GaugeModel::interval() const { return config.record_interval ? kRecordIntervals[config.record_interval] : std::max(uint32_t(100),window()/400); }
uint8_t GaugeModel::validPage(uint8_t page) const {
  if(pageEnabled(page)) return page;
  for(uint8_t i=0;i<kPageCount;++i)if(i!=kSettingsPage&&pageEnabled(i))return i;
  return kSettingsPage;
}

bool GaugeModel::setPageVisible(uint8_t page,bool visible){
  if(page>=kPageCount||page==kSettingsPage)return false;
  const uint32_t bit=uint32_t(1)<<page;
  if(!visible&&(visible_pages_&~bit&~(uint32_t(1)<<kSettingsPage))==0){
    notice="至少保留一个仪表页面";return false;
  }
  const uint32_t previous=visible_pages_;
  if(visible)visible_pages_|=bit;else visible_pages_&=~bit;
  if(save())return true;
  visible_pages_=previous;return false;
}

uint8_t GaugeModel::visiblePageCount() const {
  uint8_t count=0;for(uint8_t page=0;page<kPageCount;++page)if(pageEnabled(page))++count;
  return count;
}

void GaugeModel::tick(bool visible) {
  const uint32_t now=millis();
  if(data.palette_changed){
    data.palette_changed=false;PaletteCache p={};p.magic=0x334C4150;p.count=data.palette_count;memcpy(p.colors,data.palette,sizeof(p.colors));p.hash=paletteHash(p);
    PaletteCache old={};if(preferences_.getBytesLength("palette-v3")!=sizeof(old)||preferences_.getBytes("palette-v3",&old,sizeof(old))!=sizeof(old)||memcmp(&p,&old,sizeof(p))){if(preferences_.putBytes("palette-v3",&p,sizeof(p))!=sizeof(p))notice="色板缓存保存失败";}
  }
  if(!data.ambient_pressure_bar_abs.fresh(now,45000))data.boost_bar_gauge.valid=false;
  for(uint8_t i=0;i<kMetricCount;++i) {
    auto& state=alarms[i]; const auto& c=config.alarms[i]; const auto& m=kMetrics[i]; const auto v=value(i);
    bool active=false;
    if(c.enabled && m.severity && v.fresh(now,m.fresh_ms) && std::isfinite(v.value)) {
      active=(m.low_limit && v.value<c.low) || (m.high_limit && v.value>c.high);
      if(state.active) active=(m.low_limit && v.value<c.low+m.hysteresis) || (m.high_limit && v.value>c.high-m.hysteresis);
    }
    if(active && !state.active) { state.entered_at=now; state.acknowledged=false; if(c.sound) sound_events|=1u<<i; }
    if(!active) state.acknowledged=false;
    state.active=active;
  }
  if(!samples_ || (!visible && !config.background_record)) { recording_=false; return; }
  if(last_record_ && now-last_record_<interval()) return;
  const auto v=trendValue(config.trend_metric);
  const bool fresh=v.fresh(now,trendSpec(config.trend_metric).fresh_ms) && std::isfinite(v.value);
  // Keep gaps when paused or acquisition stopped; never repeat the same source sample.
  if(!recording_ && count_) { samples_[head_]={now,0,false}; head_=(head_+1)%capacity(); count_=std::min(count_+1,capacity()); }
  recording_=true;
  if(fresh && v.updated_at==last_source_) return;
  if(!fresh && count_ && !sample(count_-1).valid) return;
  samples_[head_]={now,v.value,fresh};
  head_=(head_+1)%capacity(); count_=std::min(count_+1,capacity());
  last_record_=now; if(fresh) last_source_=v.updated_at;
}

int GaugeModel::takeover() const {
  int best=-1;
  for(int i=0;i<kMetricCount;++i) if(alarms[i].active && !alarms[i].acknowledged && config.alarms[i].jump) {
    if(best<0 || kMetrics[i].severity>kMetrics[best].severity ||
      (kMetrics[i].severity==kMetrics[best].severity && int32_t(alarms[i].entered_at-alarms[best].entered_at)<0)) best=i;
  }
  return best;
}
void GaugeModel::acknowledge() { const int i=takeover(); if(i>=0) alarms[i].acknowledged=true; }

uint32_t GaugeModel::foregroundPages(uint8_t page) const {
  if(page==6&&config.style==2)return (1u<<6)|(1u<<3); // Reference D: gear, speed and RPM blocks.
  if(page==kPedalPage)return uint32_t(1u)<<kPedalPage;
  if(page==kLampCurrentPage||page==kPaddleTestPage)return uint32_t(1u)<<page;
  // TREND and custom pages promote only their selected metrics. Keep their own
  // page bit so shared display services such as vehicle brightness stay live.
  if(page==11&&config.trend_metric>=kMetricCount)return (uint32_t(1u)<<page)|(uint32_t(1u)<<trendSpec(config.trend_metric).page);
  if(page==kCustomPage||page==11)return uint32_t(1u)<<page;
  return page<kCustomPage?uint32_t(1u)<<page:0;
}

uint32_t GaugeModel::foregroundMetrics(uint8_t page) const {
  if(page==11&&config.trend_metric<kMetricCount)
    return uint32_t(1u)<<config.trend_metric;
  if(page!=kCustomPage)return 0;
  uint32_t mask=0;
  for(int i=0;i<config.custom_cells&&i<4;++i){
    const uint8_t metric=config.custom_metrics[i];
    if(metric<kMetricCount)mask|=uint32_t(1u)<<metric;
  }
  return mask;
}
