#pragma once
#include "encoder_speed.hpp"
#include <vector>
inline void checkControls(GaugeUi& ui,GaugeModel& model,VehicleData& data){
  // V10 ends where V11 adds the adjustable operation-click duration. Current
  // migrations retain the safer 8 ms default for the new field.
  constexpr size_t v10prefix=offsetof(GaugeConfig,operation_sound_ms);
  Preferences::storage.clear();model.defaults();model.config.data_source=2;model.config.lamp_on_ms[1]=87;
  std::vector<uint8_t> legacy10(v10prefix+4);memcpy(legacy10.data(),&model.config,v10prefix);uint32_t v10schema=10;memcpy(legacy10.data(),&v10schema,4);
  uint32_t v10hash=fixtureHash(legacy10.data(),v10prefix);memcpy(legacy10.data()+v10prefix,&v10hash,4);
  Preferences v10prefs;v10prefs.begin("obd-gauge",false);v10prefs.putBytes("config-v10",legacy10.data(),legacy10.size());
  VehicleData v10data;GaugeModel migrated10(v10data);migrated10.begin();
  assert(migrated10.config.schema==14&&migrated10.config.operation_sound_ms==8&&migrated10.config.data_source==2);
  assert(migrated10.config.lamp_on_ms[1]==87);
  // V9 ends at the new lamp timing fields. Preserve all prior settings and
  // initialize the new persistent timings to their tested 8 Hz defaults.
  constexpr size_t v9prefix=offsetof(GaugeConfig,lamp_on_ms);
  Preferences::storage.clear();model.defaults();model.config.data_source=1;model.config.v1_low_speed_mute_kph=25;
  std::vector<uint8_t> legacy9(v9prefix+4);memcpy(legacy9.data(),&model.config,v9prefix);uint32_t v9schema=9;memcpy(legacy9.data(),&v9schema,4);
  uint32_t v9hash=fixtureHash(legacy9.data(),v9prefix);memcpy(legacy9.data()+v9prefix,&v9hash,4);
  Preferences v9prefs;v9prefs.begin("obd-gauge",false);v9prefs.putBytes("config-v9",legacy9.data(),legacy9.size());
  VehicleData v9data;GaugeModel migrated9(v9data);migrated9.begin();
  assert(migrated9.config.schema==14&&migrated9.config.data_source==1&&migrated9.config.v1_low_speed_mute_kph==25);
  assert(v9data.lamp_timing[0].on_ms==63&&v9data.lamp_timing[0].return_ms==62);
  // V5 ends where V6 adds the independent gear color.
  constexpr size_t v5prefix=offsetof(GaugeConfig,gear_color);
  Preferences::storage.clear();model.defaults();model.config.custom_style=1;model.config.encoder_phases=2;
  std::vector<uint8_t> legacy5(v5prefix+4);memcpy(legacy5.data(),&model.config,v5prefix);uint32_t v5schema=5;memcpy(legacy5.data(),&v5schema,4);
  uint32_t v5hash=fixtureHash(legacy5.data(),v5prefix);memcpy(legacy5.data()+v5prefix,&v5hash,4);
  Preferences p;p.begin("obd-gauge",false);p.putBytes("config-v5",legacy5.data(),legacy5.size());
  VehicleData v5data;GaugeModel migrated5(v5data);migrated5.begin();
  assert(migrated5.config.schema==14&&migrated5.config.custom_style==1&&migrated5.config.encoder_phases==2&&migrated5.config.gear_color==0xffff);
  std::vector<uint8_t> retained5(legacy5.size());p.getBytes("config-v5",retained5.data(),retained5.size());assert(retained5==legacy5);
  // V4 persisted prefix includes two padding bytes before its checksum.
  struct V4Tail {uint8_t cells,style,metrics[4];uint32_t checksum;};
  constexpr size_t prefix=offsetof(GaugeConfig,custom_cells)+offsetof(V4Tail,checksum);
  static_assert(prefix==offsetof(GaugeConfig,encoder_reverse),"V4 checksum offset preserved");
  Preferences::storage.clear();model.defaults();model.config.custom_style=1;model.config.custom_metrics[0]=21;model.config.imu_calibrated=1;model.config.gyro_bias[0]=.12f;
  std::vector<uint8_t> legacy(prefix+4);memcpy(legacy.data(),&model.config,prefix);uint32_t schema=4;memcpy(legacy.data(),&schema,4);
  const uint32_t hash=fixtureHash(legacy.data(),prefix);memcpy(legacy.data()+prefix,&hash,4);
  p.putBytes("config-v4",legacy.data(),legacy.size());
  VehicleData v;GaugeModel migrated(v);migrated.begin();
  assert(migrated.config.schema==14&&migrated.config.custom_style==1&&migrated.config.custom_metrics[0]==21);
  assert(migrated.config.imu_calibrated&&migrated.config.gyro_bias[0]==.12f&&migrated.config.encoder_phases==4);
  std::vector<uint8_t> retained(legacy.size());p.getBytes("config-v4",retained.data(),retained.size());assert(retained==legacy);
  migrated.config.encoder_phases=2;migrated.config.encoder_reverse=1;migrated.config.encoder_acceleration=0;
  migrated.config.custom_range_enabled[0]=1;migrated.config.custom_min[0]=.2f;migrated.config.custom_max[0]=1.5f;assert(migrated.save());
  GaugeModel reloaded(v);reloaded.begin();assert(reloaded.config.encoder_reverse&&reloaded.config.encoder_phases==2&&!reloaded.config.encoder_acceleration&&reloaded.customMaximum(0)==1.5f);
  for(int bad=0;bad<5;++bad){auto c=reloaded.config;
    if(bad==0)c.encoder_phases=3;if(bad==1)c.encoder_reverse=2;if(bad==2)c.custom_max[0]=c.custom_min[0];if(bad==3)c.custom_min[0]=NAN;if(bad==4)c.custom_max[0]=10;
    c.checksum=fixtureHash(&c,offsetof(GaugeConfig,checksum));p.putBytes("config-v14",&c,sizeof(c));GaugeModel rejected(v);rejected.begin();assert(rejected.config.encoder_phases==4&&!rejected.config.custom_range_enabled[0]);
  }
  EncoderSpeed speed;speed.feed(1,100000);assert(speed.gain==1);speed.feed(1,140000);assert(speed.gain==1);speed.feed(1,180000);assert(speed.gain==5);
  speed.feed(-1,210000);assert(speed.gain==1);speed.feed(-1,500000);assert(speed.gain==1);
  model.defaults();assert(model.config.imu_forward==4&&model.config.imu_up==0);data.speed_kph.set(0,millis());ui.setPage(kSettingsPage);ui.settings_open_=true;
  auto& menu=ui.menu_;menu.editing_=false;menu.group_=11;menu.row_=0;menu.confirm();assert(model.config.encoder_reverse);menu.confirm();assert(!model.config.encoder_reverse);
  menu.confirm();assert(model.config.encoder_reverse);
  menu.row_=1;menu.confirm();assert(model.config.encoder_phases==2);
  save(ui,"controls-encoder");
  menu.group_=2;menu.row_=4;model.config.encoder_acceleration=1;
  assert(menu.rows()==6);menu.confirm();menu.confirm();
  assert(model.sound_test&&!model.sound_test_double);model.sound_test=false;
  menu.row_=5;menu.confirm();menu.confirm();assert(model.sound_test&&model.sound_test_double);
  model.sound_test=false;save(ui,"settings-short-sound");
  menu.group_=10;menu.row_=4;const auto alarm=model.config.alarms[4];menu.confirm();menu.navigateEncoder(1,5);assert(menu.draft_.custom_min[0]==5);menu.back();assert(!model.config.custom_range_enabled[0]);
  menu.confirm();menu.navigateEncoder(1,5);menu.confirm();assert(model.customMinimum(0)==5&&memcmp(&alarm,&model.config.alarms[4],sizeof(alarm))==0);
  menu.row_=5;menu.confirm();menu.navigateEncoder(-1,5);menu.confirm();assert(model.customMaximum(0)==255);save(ui,"controls-range");
  menu.row_=2;menu.confirm();menu.navigateEncoder(1,5);menu.confirm();assert(model.config.custom_metrics[0]==5&&!model.config.custom_range_enabled[0]);
  menu.group_=3;menu.row_=1;menu.confirm();int before=menu.draft_.brightness;menu.navigateEncoder(-1,5);assert(menu.draft_.brightness==before-25);menu.back();
  model.config.encoder_acceleration=0;menu.confirm();before=menu.draft_.brightness;menu.navigateEncoder(-1,5);assert(menu.draft_.brightness==before-5);menu.back();
  data.speed_kph.set(30,millis());menu.confirm();assert(menu.editing_);menu.back();data.speed_kph.set(0,millis());model.notice="";
  menu.group_=4;menu.row_=7;model.config.gear_color=0xffff;menu.confirm();assert(menu.editing_&&!menu.confirm_action_);menu.navigate(1);menu.confirm();assert(model.config.gear_color==0);save(ui,"settings-gear-color");
  menu.group_=12;menu.confirm();assert(!menu.editing_);
  menu.group_=9;menu.row_=1;model.config.data_source=0;menu.confirm();assert(model.config.data_source==1&&!menu.editing_);save(ui,"settings-data-source-ble");
  menu.confirm();assert(model.config.data_source==2&&!menu.editing_);save(ui,"settings-data-source-wifi");
  menu.row_=2;model.config.v1_low_speed_mute_kph=30;model.config.encoder_acceleration=1;menu.confirm();menu.navigateEncoder(1,2);menu.confirm();assert(model.config.v1_low_speed_mute_kph==40);save(ui,"settings-v1-low-speed-mute");
  menu.group_=12;menu.row_=0;data.heap_free=105000;data.heap_min=92000;data.heap_largest=61000;data.psram_free=7400000;data.psram_total=8388608;save(ui,"controls-status");
  auto& ecu=data.ecu_diagnostics[0];ecu.requests=128;ecu.successes=121;ecu.timeouts=2;ecu.busy=4;ecu.pending=9;ecu.busy_streak=2;ecu.backoff_until=millis()+1000;
  menu.row_=1;save(ui,"controls-ecu-status");menu.row_=0;
  menu.group_=13;menu.row_=0;data.wifi_online=true;data.wifi_ssid="OBD-Gauge-123456";data.wifi_password="DEMO23456789";data.wifi_address="192.168.4.1";data.wifi_notice="副本就绪 1024 条";save(ui,"wifi-settings");data.wifi_online=false;
  model.defaults();ui.setPage(kSettingsPage);ui.settings_open_=true;menu.group_=-1;menu.row_=0;menu.editing_=false;menu.scroll_y_=0;preview_now=410000;
  save(ui,"settings-touch-list");menu.confirm();for(int i=0;i<12;++i){preview_now+=16;menu.tick();save(ui,"settings-enter-"+std::to_string(i));}
  menu.back();preview_now+=200;menu.tick();menu.group_=-1;menu.row_=0;menu.scroll_y_=0;
  for(int i=0;i<8;++i){menu.drag(-12,false);preview_now+=16;save(ui,"settings-drag-"+std::to_string(i));}menu.drag(0,true);
  for(int i=0;i<8;++i){preview_now+=16;menu.tick();save(ui,"settings-inertia-"+std::to_string(i));}
  model.defaults();model.config.style=1;ui.settings_open_=false;ui.setPage(4);preview_now=420000;data.speed_kph.set(0,preview_now);data.coolant_c.set(0,preview_now);ui.render(true);
  ++preview_now;data.speed_kph.set(160,preview_now);data.coolant_c.set(120,preview_now);const uint32_t bar_started=preview_now;for(int t=0;t<=240;t+=30){preview_now=bar_started+t;save(ui,"bar-smooth-"+std::to_string(t));}
  model.defaults();for(int i=0;i<kMetricCount;++i)model.config.alarms[i].jump=0;
  model.config.page_return=0;ui.settings_open_=false;
  // Cached vs uncached complete rendering, including values shrinking, stale data,
  // alarms flashing/clearing, theme changes and new ranges. Same simulated time.
  const size_t bytes=480*222*2;std::vector<uint8_t> expected(bytes),cached(bytes);
  for(int style=1;style<=2;++style)for(int page:{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15}){
    model.config.style=style;ui.setPage(page);
    for(int state=0;state<6;++state){preview_now+=20;
      data.rpm.set(state%2?8:8888,millis());data.speed_kph.set(state%2?8:188,millis());data.coolant_c.set(92,millis());
      data.boost_bar_gauge.set(.8f,millis());data.gear_updated_at=data.clutch_updated_at=millis();data.engaged_gear=state%2?1:8;
      data.rpm.valid=state!=2;data.tires[0].temperature_c.valid=state!=2;
      model.alarms[3].active=state==3;model.alarms[13].active=state==3;model.config.bar_color=state==4?0xf800:0x147f;
      model.config.custom_cells=2+state%3;model.config.custom_style=state%2;model.config.custom_range_enabled[0]=state==5;model.config.custom_min[0]=20;model.config.custom_max[0]=150;
      ui.static_cache_enabled_=false;ui.render(true);memcpy(expected.data(),ui.canvas_.getBuffer(),bytes);
      ui.static_cache_enabled_=true;ui.dirty_=true;ui.render(false);memcpy(cached.data(),ui.canvas_.getBuffer(),bytes);
      if(expected!=cached){printf("Static equivalence failure page=%d style=%d state=%d\n",page,style,state);abort();}
      const auto builds=data.static_builds;ui.dirty_=true;ui.render(false);assert(data.static_builds==builds);assert(!memcmp(expected.data(),ui.canvas_.getBuffer(),bytes));
    }
  }
  model.alarms[3].active=model.alarms[13].active=false;
  printf("Controls: V9/V5/V4 migration / V14 persistence / invalid ranges / acceleration / menu locks / cached pixel equivalence passed\n");
}
