#pragma once
#include "legacy_config.hpp"

inline uint32_t fixtureHash(const void* bytes,size_t length){
  uint32_t hash=2166136261u;const auto* p=static_cast<const uint8_t*>(bytes);
  for(size_t i=0;i<length;++i)hash=(hash^p[i])*16777619u;return hash;
}
inline void checkPageMigration(){
  Preferences::storage.clear();
  VehicleData data;
  GaugeModel base(data);
  base.defaults();
  assert(base.config.data_source==0);
  GaugeConfig legacy=base.config;
  legacy.default_page=4;
  legacy.last_page=24;
  legacy.data_source=2;
  legacy.imu_calibrated=1;
  legacy.gyro_bias[0]=0.12f;
  legacy.checksum=fixtureHash(&legacy,offsetof(GaugeConfig,checksum));
  Preferences prefs;
  prefs.begin("obd-gauge",false);
  constexpr uint32_t settings=1u<<kSettingsPage;
  for(bool keepAnother : {false,true}){
    const uint32_t pages=settings|(1u<<24)|(keepAnother ? 1u<<kPaddleTestPage : 0u);
    const uint8_t expected=keepAnother ? kPaddleTestPage : legacy.default_page;
    prefs.putBytes("config-v14",&legacy,sizeof legacy);
    prefs.putBytes("page-list-v1",&pages,sizeof pages);
    for(int boot=0;boot<2;++boot){
      GaugeModel reloaded(data);
      reloaded.begin();
      assert(reloaded.config.last_page==expected&&reloaded.config.default_page==4);
      assert(reloaded.config.data_source==2&&reloaded.config.imu_calibrated==1);
      assert(reloaded.config.gyro_bias[0]==0.12f);
      assert(reloaded.visiblePageCount()==2&&reloaded.pageEnabled(expected));
      uint32_t saved=0;
      assert(prefs.getBytes("page-list-v1",&saved,sizeof saved)==sizeof saved);
      assert(saved==(settings|(1u<<expected)));
      GaugeConfig stored;
      assert(prefs.getBytes("config-v14",&stored,sizeof stored)==sizeof stored);
      assert(stored.last_page==expected&&stored.checksum==fixtureHash(&stored,offsetof(GaugeConfig,checksum)));
    }
  }
  Preferences::storage.clear();
  printf("TWAI default / v14 page migration / second boot passed\n");
}
inline void checkCustomPersistence(){
  static_assert(offsetof(GaugeConfig,custom_cells)==offsetof(LegacyGaugeConfig,checksum),"V3 prefix must not change");
  static_assert(sizeof(LegacyGaugeConfig)==offsetof(GaugeConfig,custom_cells)+4,"V3 size must match");
  Preferences::storage.clear();VehicleData d;GaugeModel base(d);base.defaults();LegacyGaugeConfig old;
  memcpy(&old,&base.config,offsetof(LegacyGaugeConfig,checksum));
  old.schema=3;old.enabled_pages=0x7fff;old.style=2;old.touch=0;old.bar_color=0x07e0;old.palette_slot=7;
  old.imu_calibrated=1;old.gyro_bias[0]=0.12f;old.default_page=14;old.last_page=12;
  old.checksum=fixtureHash(&old,offsetof(LegacyGaugeConfig,checksum));
  Preferences p;p.begin("obd-gauge",false);p.putBytes("config-v3",&old,sizeof old);
  GaugeModel migrated(d);migrated.begin();
  assert(migrated.config.schema==14&&migrated.config.style==2&&migrated.config.touch==0&&migrated.config.v1_low_speed_mute_kph==30);
  assert(migrated.config.bar_color==0x07e0&&migrated.config.palette_slot==7);
  assert(migrated.config.imu_calibrated==1&&migrated.config.gyro_bias[0]==0.12f);
  assert(migrated.config.default_page==14&&migrated.config.last_page==12&&migrated.pageEnabled(kCustomPage));
  assert(migrated.config.custom_cells==3&&migrated.config.custom_metrics[0]==4);
  LegacyGaugeConfig unchanged;p.getBytes("config-v3",&unchanged,sizeof unchanged);assert(!memcmp(&unchanged,&old,sizeof old));
  migrated.config.custom_cells=4;migrated.config.custom_style=1;migrated.config.custom_metrics[0]=21;assert(migrated.save());
  GaugeModel reloaded(d);reloaded.begin();assert(reloaded.config.custom_cells==4&&reloaded.config.custom_style==1&&reloaded.config.custom_metrics[0]==21);
  assert(reloaded.foregroundPages(kCustomPage)==(1u<<kCustomPage));
  assert((reloaded.foregroundMetrics(kCustomPage)&(1u<<21))!=0);
  assert(reloaded.foregroundPages(kSettingsPage)==0&&reloaded.foregroundPages(14)==(1u<<14));
  for(int field=0;field<3;++field){auto bad=reloaded.config;if(field==0)bad.custom_cells=5;if(field==1)bad.custom_style=2;if(field==2)bad.custom_metrics[3]=255;
    bad.checksum=fixtureHash(&bad,offsetof(GaugeConfig,checksum));p.putBytes("config-v14",&bad,sizeof bad);
    GaugeModel rejected(d);rejected.begin();assert(rejected.config.custom_cells==3&&rejected.config.custom_style==0&&rejected.config.custom_metrics[3]==9);
  }
  Preferences::storage.clear();printf("V3 migration / calibration preservation / V14 roundtrip / invalid custom config checks passed\n");
}

inline void checkLiveBars(GaugeUi& ui,GaugeModel& model,VehicleData& data){
  GaugeUi::RollingTextState roll;roll.update("12.1",1000);assert(!roll.rolling);
  roll.update("12.0",1100);assert(!roll.rolling&&roll.old=="12.0"&&roll.text=="12.0");
  roll.update("12.0",1220);assert(!roll.rolling);
  roll.update("100",1300);assert(!roll.rolling);
  model.defaults();data.speed_kph.set(0,millis());
  // Values remain live while the fill follows each new sample over 100 ms.
  {
    const bool old_static=ui.draw_static_,old_only=ui.static_only_;
    ui.draw_static_=true;ui.static_only_=false;
    GaugeUi::MetricView pedal={"PEDAL TRAVEL","%",&data.pedal_travel_pct,0,100,-1,101,1,false};
    data.pedal_travel_pct.set(0,millis());ui.drawLargeBar(pedal,4);
    data.pedal_travel_pct.set(100,millis());ui.drawLargeBar(pedal,4);
    assert(ui.canvas_.readPixel(440,46)!=model.config.bar_color);
    preview_now+=50;ui.drawLargeBar(pedal,4);
    assert(ui.canvas_.readPixel(120,46)==model.config.bar_color);
    assert(ui.canvas_.readPixel(440,46)!=model.config.bar_color);
    data.pedal_travel_pct.set(0,millis());ui.drawLargeBar(pedal,4);
    assert(ui.canvas_.readPixel(120,46)==model.config.bar_color);
    preview_now+=100;ui.drawLargeBar(pedal,4);
    assert(ui.canvas_.readPixel(120,46)!=model.config.bar_color);
    GaugeUi::BarMotion motion;
    assert(motion.update(1,0,true,1000)==0);
    assert(motion.update(1,100,true,1000)==0);
    assert(motion.update(1,100,true,1050)==50);
    assert(motion.update(1,20,true,1050)==50);
    assert(motion.update(1,20,true,1100)==35);
    assert(motion.update(1,20,true,1150)==20);
    assert(motion.update(1,0,false,1160)==0);
    ui.draw_static_=old_static;ui.static_only_=old_only;
    printf("Live values / 100 ms bar rise / mid-flight retarget / invalid reset passed\n");
  }
}

inline void renderCustomChecks(GaugeUi& ui,GaugeModel& model,VehicleData& data){
  checkLiveBars(ui,model,data);
  ui.setPage(14);ui.navigate(1);assert(ui.currentPage()==kCustomPage);
  ui.navigate(1);assert(ui.currentPage()==kPedalPage);
  ui.navigate(1);assert(ui.currentPage()==kV1Page);ui.navigate(1);assert(ui.currentPage()==kLampTestPage);
  ui.navigate(1);assert(ui.currentPage()==kReverseLampTestPage);
  ui.navigate(1);assert(ui.currentPage()==kFrontFogTestPage);
  ui.navigate(1);assert(ui.currentPage()==kLampCurrentPage);
  ui.navigate(1);assert(ui.currentPage()==kPaddleTestPage);ui.navigate(1);assert(ui.currentPage()==kSettingsPage);
  ui.navigate(1);assert(ui.currentPage()==kSettingsPage);
  ui.navigate(-1);assert(ui.currentPage()==kPaddleTestPage);
  ui.navigate(-1);assert(ui.currentPage()==kLampCurrentPage);
  ui.navigate(-1);assert(ui.currentPage()==kFrontFogTestPage);
  ui.navigate(-1);assert(ui.currentPage()==kReverseLampTestPage);
  ui.navigate(-1);assert(ui.currentPage()==kLampTestPage);ui.navigate(-1);assert(ui.currentPage()==kV1Page);
  ui.navigate(-1);assert(ui.currentPage()==kPedalPage);ui.navigate(-1);assert(ui.currentPage()==kCustomPage);
  ui.setPage(0);ui.navigate(-1);assert(ui.currentPage()==0);
  model.config.bar_color=0x07E0;ui.render(true);
  assert(ui.canvas_.readPixel(19,0)==0x6C56&&ui.canvas_.readPixel(20,0)==TFT_BLACK);
  ui.setPage(kSettingsPage);ui.render(true);assert(ui.canvas_.readPixel(479,0)==0x6C56);
  ui.setPage(12);ui.render(true);assert(ui.canvas_.readPixel(10,4)!=model.config.bar_color);
  model.setPageVisible(kCustomPage,false);ui.setPage(14);ui.navigate(1);assert(ui.currentPage()==kPedalPage);
  model.setPageVisible(kCustomPage,true);assert(model.validPage(kCustomPage)==kCustomPage);
  ui.menu_.group_=10;ui.menu_.row_=0;ui.menu_.confirm();ui.menu_.navigate(1);ui.menu_.confirm();assert(model.config.custom_cells==4);
  ui.menu_.row_=1;ui.menu_.confirm();assert(model.config.custom_style==1&&!ui.menu_.editing_);
  ui.menu_.row_=2;ui.menu_.confirm();ui.menu_.navigate(1);ui.menu_.back();assert(model.config.custom_metrics[0]==4);
  ui.menu_.confirm();ui.menu_.navigate(1);ui.menu_.confirm();assert(model.config.custom_metrics[0]==5);
  VehicleData testData;GaugeModel persisted(testData);persisted.begin();assert(persisted.config.custom_cells==4&&persisted.config.custom_style==1&&persisted.config.custom_metrics[0]==5);
  data.speed_kph.set(68,millis());ui.menu_.confirm();assert(ui.menu_.editing_);ui.menu_.back();
  model.config.custom_metrics[0]=4;model.config.custom_metrics[1]=3;model.config.custom_metrics[2]=0;model.config.custom_metrics[3]=9;
  data.rpm.set(2500,millis());data.coolant_c.set(92,millis());data.intake_temp_c.set(36,millis());
  model.config.bar_color=0x147f;ui.setPage(kCustomPage);
  for(int style=0;style<2;++style)for(int cells=2;cells<=4;++cells){model.config.custom_cells=cells;model.config.custom_style=style;
    save(ui,"custom-"+std::string(style?"ring":"bar")+"-"+std::to_string(cells));
  }
  const uint32_t expected=(1u<<4)|(1u<<3)|(1u<<0)|(1u<<9);
  assert(model.foregroundPages(kCustomPage)==(1u<<kCustomPage));
  assert(model.foregroundMetrics(kCustomPage)==expected);
  data.speed_kph.valid=false;model.alarms[3].active=true;model.config.alarms[3].jump=0;data.rpm.set(4800,millis());
  save(ui,"custom-missing-alarm");model.alarms[3].active=false;
  // Exercise every selectable source in the narrowest rings, including long values.
  model.config.custom_cells=4;
  for(int id=0;id<kMetricCount;++id){for(int i=0;i<4;++i)model.config.custom_metrics[i]=id;ui.render(true);}
  data.battery_a.set(-79.9f,millis());data.torque_nm.set(499.9f,millis());data.oil_c.set(159.9f,millis());data.boost_bar_gauge.set(1.99f,millis());
  const uint8_t extremes[]={6,22,1,21};memcpy(model.config.custom_metrics,extremes,4);save(ui,"custom-ring-long-values");
  model.config.custom_cells=2;model.config.custom_metrics[0]=model.config.custom_metrics[1]=6;
  for(int style=0;style<2;++style){model.config.custom_style=style;
    data.battery_a.set(-40,millis());save(ui,std::string("custom-current-")+(style?"ring":"bar")+"-negative");
    data.battery_a.set(0,millis());save(ui,std::string("custom-current-")+(style?"ring":"bar")+"-zero");
    data.battery_a.set(40,millis());save(ui,std::string("custom-current-")+(style?"ring":"bar")+"-positive");
  }
  ui.setPage(kSettingsPage);ui.settings_open_=true;ui.menu_.group_=10;ui.menu_.row_=0;save(ui,"custom-settings");
  ui.menu_.row_=4;save(ui,"custom-settings-slots");
  printf("Custom navigation / disabled-page skip / menu save-cancel-readonly / all 23 metrics / demand mask checks passed\n");
}
