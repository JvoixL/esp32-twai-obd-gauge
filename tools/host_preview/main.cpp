// Runs the production page code and the production LovyanGFX sprite rasterizer.
// Only time, persistent storage and hardware are replaced by deterministic fixtures.
#include "Arduino.h"
#include <LovyanGFX.hpp>
#include <fstream>
#include <filesystem>
#include <cassert>
#include <memory>
#include <vector>
#ifdef NDEBUG
#error Host checks require active assertions
#endif
#define private public
#include "gauge_ui.hpp"
#include "buzzer.hpp"
#include "environment_decode.hpp"
#include "color_contrast.hpp"
#include "ui_fonts.hpp"
#undef private

namespace lgfx { inline namespace v1 { void pinMode(int_fast16_t,pin_mode_t){} } }
bool DriveRecorder::readHistory(uint32_t back,DriveRecord& r,PedalRecord* p){r={1024-back,41,1832000,1080,3250,920,985,820,14200,210,-170,uint16_t(127|drive_record::kPedalExtension|drive_record::kPedal1Valid|drive_record::kPedal2Valid|drive_record::kBrakeValid|drive_record::kBrakeSwitchValid|drive_record::kBrakeLightOn),0};if(p)*p={109,110,80};return true;}
void DriveRecorder::reviewEvent(uint8_t){}
void DriveRecorder::reviewTrip(uint32_t){}
void DriveRecorder::adjacentTrip(int){}

void save(GaugeUi& ui,const std::string& name,bool render=true){
  if(render)ui.render(true);
  std::ofstream f("design/preview-tech-trial/"+name+".ppm",std::ios::binary);
  f<<"P6\n480 222\n255\n";
  for(int y=0;y<222;++y)for(int x=0;x<480;++x){uint16_t c=ui.canvas_.readPixel(x,y);char p[3]={char(((c>>11)&31)*255/31),char(((c>>5)&63)*255/63),char((c&31)*255/31)};f.write(p,3);}
  printf("Rendered %s\n",name.c_str());
}
#include "custom_checks.hpp"
#include "boot_checks.hpp"
#include "encoder_checks.hpp"
#include "event_context_checks.hpp"
#include "controls_checks.hpp"
#include "wifi_elm_checks.hpp"
#include "pixel_checks.hpp"
#include "touch_checks.hpp"
#include "v1_checks.hpp"
#include "brightness_checks.hpp"
#include "ble_elm_checks.hpp"
#include "uds_checks.hpp"
#include "lamp_checks.hpp"
#define private public
#include "wifi_checks.hpp"
#undef private
int main(){
  if(std::getenv("GAUGE_PAGE_LIST_ONLY")){
    Preferences::storage.clear();preview_now=200000;
    VehicleData data;GaugeModel model(data);model.begin();
    data.speed_kph.set(60,preview_now);
    DriveRecorder recorder(model);lgfx::LGFX_Device display;
    GaugeUi ui(display,model,recorder);assert(ui.begin());
    ui.setPage(kSettingsPage);ui.settings_open_=true;ui.menu_.group_=14;ui.menu_.row_=0;
    save(ui,"page-list-all");assert(model.visiblePageCount()==24);
    ui.menu_.confirm();assert(!model.pageEnabled(0));
    ui.menu_.group_=4;ui.menu_.row_=0;ui.menu_.confirm();ui.menu_.navigate(1);ui.menu_.confirm();
    assert(model.config.style==2); // Settings stay editable at 60 km/h.
    for(uint8_t page=2;page<kPageCount;++page)if(page!=kSettingsPage)
      assert(model.setPageVisible(page,false));
    assert(model.visiblePageCount()==2);
    assert(!model.setPageVisible(1,false));assert(model.pageEnabled(1));
    ui.menu_.group_=14;ui.menu_.row_=1;save(ui,"page-list-one-page");
    VehicleData restored_data;GaugeModel restored(restored_data);restored.begin();
    assert(restored.visiblePageCount()==2&&restored.pageEnabled(1));
    assert(!restored.pageEnabled(kPaddleTestPage));
    ui.settings_open_=false;ui.setPage(1);ui.navigate(1);assert(ui.currentPage()==kSettingsPage);
    ui.navigate(-1);assert(ui.currentPage()==1);
    assert(model.setPageVisible(kV1Page,true));
    assert(model.setPageVisible(1,false));
    assert(model.validPage(1)==kV1Page);
    printf("Page list persistence, single-page guard and moving settings passed\n");return 0;
  }
  if(std::getenv("GAUGE_V1_FIX_ONLY")){
    Preferences::storage.clear();
    VehicleData data;GaugeModel model(data);model.defaults();
    preview_now=100000;
    DriveRecorder recorder(model);lgfx::LGFX_Device display;
    GaugeUi ui(display,model,recorder);assert(ui.begin());
    ui.setPage(kSettingsPage);ui.touchTap(220,100);assert(ui.settingsOpen());
    save(ui,"v1-fix-settings-open");
    ui.touchTap(20,15);assert(!ui.settingsOpen());
    ui.touchSwipe(1);assert(ui.currentPage()!=kSettingsPage);
    ui.setPage(kSettingsPage);ui.touchTap(220,100);assert(ui.settingsOpen());
    ui.touchSwipe(-1);assert(ui.currentPage()!=kSettingsPage);
    ui.setPage(kSettingsPage);ui.touchTap(220,100);assert(ui.settingsOpen());
    ui.touchSwipe(1);assert(ui.currentPage()!=kSettingsPage);
    data.v1.active=data.v1.connected=data.v1.alert=true;
    data.v1.band=VehicleData::V1Band::kKa;
    data.v1.direction=VehicleData::V1Direction::kAhead;
    data.v1.frequency_ghz=34.700f;data.v1.bogey_count=2;data.v1.strength=8;
    ui.setPage(kV1Page);data.switch_illumination_valid=true;
    data.switch_illumination_raw=1;data.switch_illumination_updated_at=100000;
    save(ui,"v1-fix-first-light-sample");assert(!ui.v1_lights_on_);
    preview_now=110000;data.switch_illumination_updated_at=110000;
    save(ui,"v1-fix-night-stable");assert(ui.v1_lights_on_);
    preview_now=120000;data.switch_illumination_raw=0;data.switch_illumination_updated_at=120000;
    save(ui,"v1-fix-day-candidate");assert(ui.v1_lights_on_);
    for(int i=1;i<6;++i){preview_now+=10000;data.switch_illumination_updated_at=preview_now;ui.render(true);}
    assert(!ui.v1_lights_on_);
    printf("V1 cadence debounce and settings touch exit passed\n");return 0;
  }
  if(std::getenv("GAUGE_PROGRESS_ONLY")){
    VehicleData data;GaugeModel model(data);model.defaults();
    DriveRecorder recorder(model);lgfx::LGFX_Device display;GaugeUi ui(display,model,recorder);
    assert(ui.begin());ui.render(true);
    for(int p=0;p<kPageCount;++p){
      const uint32_t static_builds=data.static_builds;
      ui.setPage(uint8_t(p));
      if(p!=0)assert(ui.page_frame_pending_);
      ui.render(false);
      assert(!ui.page_frame_pending_);
      if(p!=0)assert(data.static_builds==static_builds);
      const int position=p==kSettingsPage?kPageCount-1:p>kSettingsPage?p-1:p;
      const int length=std::max(1,int(uint32_t(position+1)*480/kPageCount));
      assert(ui.canvas_.readPixel(length-1,0)==0x6C56);
      if(length<480)assert(ui.canvas_.readPixel(length,0)!=0x6C56);
      if(p==kSettingsPage)assert(ui.draw_menu_header_);
    }
    ui.setPage(0);ui.render(false);
    const uint32_t renders=data.render_count,static_builds=data.static_builds;
    assert(ui.canBatchPageNavigation());
    for(int i=0;i<8;++i)ui.navigateEncoder(1,1);
    assert(ui.currentPage()==8&&data.render_count==renders);
    ui.render(false);
    assert(data.render_count==renders+1&&data.static_builds==static_builds);
    const int end=(ui.currentPage()+1)*profile::kWidth/model.visiblePageCount();
    assert(ui.canvas_.readPixel(end-1,0)==0x6C56);
    assert(ui.canvas_.readPixel(end,0)!=0x6C56);
    ui.setPage(1);ui.render(false);
    std::vector<uint8_t> first_frame(480*222*2);
    memcpy(first_frame.data(),ui.canvas_.getBuffer(),first_frame.size());
    const uint32_t before_cache=data.static_builds;
    ui.dirty_=true;ui.render(false);
    assert(data.static_builds==before_cache+1);
    assert(!memcmp(first_frame.data(),ui.canvas_.getBuffer(),first_frame.size()));
    ui.setPage(13);ui.render(false);
    ui.recorder_open_=true;assert(!ui.canBatchPageNavigation());
    ui.recorder_open_=false;
    const uint32_t recorder_renders=data.render_count;
    preview_now+=16;ui.render(false);assert(data.render_count==recorder_renders);
    preview_now+=84;ui.render(false);assert(data.render_count==recorder_renders+1);
    ui.dirty_=true;ui.render(false);assert(data.render_count==recorder_renders+2);
    printf("%u progress lengths, batched navigation, deferred cache and recorder cadence passed\n",unsigned(kPageCount));
    return 0;
  }
  if(std::getenv("GAUGE_LAMP_LAYOUT_ONLY")){
    VehicleData data;GaugeModel model(data);model.begin();
    DriveRecorder recorder(model);lgfx::LGFX_Device display;GaugeUi ui(display,model,recorder);
    if(!ui.begin())return 1;
    for(uint8_t group=0;group<VehicleData::kLampTestModeCount;++group){
      data.lamp_test_mask=uint8_t(1u<<group);
      ui.setPage(kLampTestPage+group);
      data.lamp_test[group].commanded_on=false;
      data.lamp_test[group].status="RELEASE ACK";
      save(ui,"lamp-test-"+std::to_string(group)+"-off");
      assert(ui.canvas_.readPixel(20,120)==TFT_BLACK);
      data.lamp_test[group].commanded_on=true;
      data.lamp_test[group].status="ON ACK";
      save(ui,"lamp-test-"+std::to_string(group)+"-on");
      assert(ui.canvas_.readPixel(20,120)==(group==0?0x5800:0x3A94));
    }
    data.lamp_test_mask=0;
    data.lamp_current.valid=true;data.lamp_current.updated_at=preview_now;
    for(uint8_t channel=0;channel<35;++channel)data.lamp_current.channels_ma[channel]=0;
    for(uint8_t channel:{uint8_t(12),uint8_t(25),uint8_t(26),uint8_t(29),uint8_t(20),uint8_t(22)})
      data.lamp_current.channels_ma[channel]=100+channel*37;
    ui.setPage(kLampCurrentPage);save(ui,"lamp-current-position-layout");
    ui.touchTap(240,50);assert(model.lamp_current_hz==5);
    save(ui,"lamp-current-rate-5hz");
    ui.touchTap(240,50);assert(model.lamp_current_hz==10);
    save(ui,"lamp-current-rate-10hz");
    GaugeModel restored(data);restored.begin();assert(restored.lamp_current_hz==10);
    ui.touchTap(240,50);assert(model.lamp_current_hz==1);
    model.config.custom_cells=4;model.config.custom_style=0;
    model.config.custom_metrics[0]=4;model.config.custom_metrics[1]=3;
    model.config.custom_metrics[2]=0;model.config.custom_metrics[3]=9;
    data.speed_kph.set(68,preview_now);data.rpm.set(2500,preview_now);
    data.coolant_c.set(92,preview_now);data.intake_temp_c.set(36,preview_now);
    ui.setPage(kCustomPage);save(ui,"custom-four-bars-two-rows");
    return 0;
  }
  if(std::getenv("GAUGE_REVISIONS_ONLY")){
    Buzzer buzzer(4);buzzer.begin();buzzer.configure(3,true,true,8);
    buzzer.click();assert(preview_tone_hz==3000&&preview_tone_duty==128);
    const uint32_t click_end=buzzer.phase_deadline_;
    preview_now+=4;buzzer.click();assert(buzzer.phase_deadline_==click_end);
    preview_now+=4;previewFireTimers();assert(preview_tone_duty==0);
    buzzer.update();assert(!buzzer.busy());
    buzzer.configure(1,true,true,12);buzzer.click();assert(preview_tone_duty==96&&buzzer.duration_ms_==12);
    preview_now+=12;previewFireTimers();buzzer.update();
    buzzer.configure(2,true,true,8);buzzer.click();assert(preview_tone_duty==112);
    buzzer.alertOnce();assert(preview_tone_hz==2400&&buzzer.duration_ms_==75);
    buzzer.alertDouble();assert(preview_tone_hz==2800&&buzzer.duration_ms_==70&&buzzer.gap_ms_==75);
    VehicleData data;GaugeModel model(data);model.defaults();
    assert(model.config.time_div==2&&kTimeDivSeconds[2]==30);
    DriveRecorder recorder(model);lgfx::LGFX_Device display;GaugeUi ui(display,model,recorder);
    if(!ui.begin())return 1;
    auto& menu=ui.menu_;menu.group_=5;menu.row_=1;
    menu.confirm();menu.navigate(-1);menu.confirm();
    assert(model.config.time_div==7&&kTimeDivSeconds[7]==20&&model.window()==160000);
    menu.confirm();menu.navigate(1);menu.confirm();assert(model.config.time_div==2);
    assert(ui_fonts::chinese.find(0x95e8)&&ui_fonts::caption.find(0x95e8));
    assert(ui_fonts::chinese.find(0x7eea)&&ui_fonts::caption.find(0x6269));
    printf("Separate operation and alarm sound / 20-second axis / Chinese glyph passed\n");
    return 0;
  }
  if(std::getenv("GAUGE_UDS_ONLY")){checkUdsPolling();return 0;}
  if(std::getenv("GAUGE_BAR_ONLY")){
    VehicleData data;GaugeModel model(data);model.defaults();DriveRecorder recorder(model);
    lgfx::LGFX_Device display;GaugeUi ui(display,model,recorder);
    if(!ui.begin())return 1;
    checkLiveBars(ui,model,data);return 0;
  }
  float decoded=0;
  assert(decodeCabinHumidity(0x73,decoded)&&decoded==57.5f);
  assert(!decodeCabinHumidity(0xE4,decoded)&&decoded==114.0f);
  assert(decodeWindshieldTemperature(0xC0,decoded)&&decoded==30.5f);
  checkBrightnessControl();
  checkBleElmProtocol();checkWifiElmProtocol();
  checkUdsPolling();
  checkLampTest();
  checkWifi();
  checkV1Protocol();
  checkTouch();
  checkEncoder();
  checkEventContext();
  checkPageMigration();
  checkCustomPersistence();
  std::filesystem::create_directories("design/preview-tech-trial");
  VehicleData data;GaugeModel model(data);model.begin();DriveRecorder recorder(model);lgfx::LGFX_Device display;GaugeUi ui(display,model,recorder);
  if(!ui.begin())return 1;
  ui.setPage(kLampTestPage);preview_now=305000;
  ui.touchTap(20,70);assert(data.lamp_timing[0].on_ms==64&&data.lamp_timing[0].return_ms==63);
  ui.touchTap(280,70);assert(data.lamp_timing[0].on_ms==74);
  ui.touchTap(440,70);assert(data.lamp_timing[0].return_ms==73);
  ui.saveLampTiming(true);VehicleData persisted_lamp_data;GaugeModel persisted_lamp(persisted_lamp_data);persisted_lamp.begin();
  assert(persisted_lamp_data.lamp_timing[0].on_ms==74&&persisted_lamp_data.lamp_timing[0].return_ms==73);
  data.lamp_timing[0]={500,500};ui.adjustLampTiming(0,0,1,1);
  assert(data.lamp_timing[0].on_ms==455&&data.lamp_timing[0].return_ms==454);
  data.lamp_timing[0]={50,50};ui.adjustLampTiming(0,0,1,1);assert(data.lamp_timing[0].on_ms==50&&data.lamp_timing[0].return_ms==50);
  data.lamp_timing[0].on_ms=4999;ui.adjustLampTiming(0,1,1,1);assert(data.lamp_timing[0].on_ms==5000);
  data.lamp_timing[0]={74,73};model.config.lamp_on_ms[0]=74;model.config.lamp_return_ms[0]=73;
  ui.touchTap(240,130);assert(data.lamp_toggle_requests==1&&!strcmp(data.lamp_test[0].status,"QUEUED"));
  data.lamp_toggle_requests=0;ui.setPage(kReverseLampTestPage);ui.touchTap(240,130);assert(data.lamp_toggle_requests==2);
  data.lamp_toggle_requests=0;ui.setPage(kFrontFogTestPage);ui.touchTap(240,130);assert(data.lamp_toggle_requests==4);
  preview_now+=3001;ui.tick();assert(model.config.last_page==kFrontFogTestPage);
  VehicleData persisted_page_data;GaugeModel persisted_page(persisted_page_data);persisted_page.begin();
  assert(persisted_page.config.last_page==kFrontFogTestPage&&persisted_page.validPage(persisted_page.config.last_page)==kFrontFogTestPage);
  printf("Lamp pages: continuous 1-10 Hz / 1-5000 ms / V14 persistence / start-stop touch mapping passed\n");
  data.lamp_toggle_requests=0;for(auto& timing:data.lamp_timing)timing=VehicleData::LampTiming{};
  for(auto& state:data.lamp_test)state=VehicleData::LampTestState{};
  assert(textOnRgb565(0xFFFF)==TFT_BLACK&&textOnRgb565(0xFFE0)==TFT_BLACK);
  assert(textOnRgb565(0x147F)==TFT_WHITE&&textOnRgb565(0xF800)==TFT_WHITE);
  ui.setPage(kLampTestPage);assert(!ui.lamp_control_mode_);ui.confirm();
  assert(ui.lamp_control_mode_&&!ui.lamp_editing_&&ui.lamp_selection_==0);
  save(ui,"lamp-encoder-select");ui.navigateEncoder(1,1);assert(ui.lamp_selection_==1);ui.confirm();assert(ui.lamp_editing_);save(ui,"lamp-encoder-edit");
  ui.navigateEncoder(1,1);assert(data.lamp_timing[0].on_ms==64);ui.confirm();assert(!ui.lamp_editing_);
  ui.navigateEncoder(1,1);assert(ui.lamp_selection_==2);ui.navigateEncoder(1,1);assert(ui.lamp_selection_==3);
  ui.confirm();assert(data.lamp_toggle_requests==1);data.lamp_toggle_requests=0;data.lamp_test_mask=1;
  data.lamp_test[0].commanded_on=true;
  model.config.bar_color=0xFFFF;save(ui,"lamp-encoder-active-light");assert(ui.canvas_.readPixel(20,120)==0x5800);
  {bool light_text=false;for(int y=118;y<175&&!light_text;++y)for(int x=100;x<380;++x)if(ui.canvas_.readPixel(x,y)==TFT_WHITE){light_text=true;break;}assert(light_text);}
  data.lamp_test_mask=0;data.lamp_test[0].commanded_on=false;model.config.bar_color=0x147F;ui.back();assert(!ui.lamp_control_mode_&&ui.currentPage()==kLampTestPage);
  ui.navigateEncoder(1,1);assert(ui.currentPage()==kReverseLampTestPage);
  printf("Lamp encoder: select / edit / start-stop / long-back / dark-fill contrast passed\n");
  // A lamp-page to regular-page transition must replace the complete canvas,
  // not only the two live-value bands.
  ui.setPage(0);ui.render(true);std::vector<uint16_t> page0(size_t(profile::kWidth)*profile::kHeight);
  for(int y=0;y<profile::kHeight;++y)for(int x=0;x<profile::kWidth;++x)page0[size_t(y)*profile::kWidth+x]=ui.canvas_.readPixel(x,y);
  ui.setPage(kFrontFogTestPage);ui.render(false);ui.setPage(0);ui.render(false);
  size_t navigation_mismatches=0;for(int y=0;y<profile::kHeight;++y)for(int x=0;x<profile::kWidth;++x)
    if(page0[size_t(y)*profile::kWidth+x]!=ui.canvas_.readPixel(x,y))++navigation_mismatches;
  assert(navigation_mismatches==0);
  printf("Lamp navigation: cached page fully replaces lamp canvas passed\n");
  auto set=[&](LiveValue& v,float f){v.set(f,millis());};
  set(data.coolant_c,92);set(data.oil_c,98.5);set(data.battery_v,14.2);set(data.battery_a,-20.4);
  const GaugeUi::MetricView current={"CURRENT","A",&data.battery_a,-80,80,-70,70,1,false};
  assert(ui.valueText(current)=="-20.4");
  set(data.battery_a,-0.001);assert(ui.valueText(current)=="0.0");
  set(data.battery_a,-20.4);
  set(data.generator_load_pct,67);set(data.battery_temp_c,28);set(data.speed_kph,108);data.diag_load_pct=18;
  data.can_online=true;data.load_updated_at=millis();
  set(data.boost_bar_abs,1.82);set(data.boost_bar_gauge,0.82);set(data.intake_temp_c,32);set(data.rpm,3250);set(data.torque_nm,236.5);
  set(data.humidity_pct,53.5);set(data.windshield_temp_c,30.5);
  set(data.pedal_position_pct,42.7);set(data.pedal_position2_pct,43.1);set(data.pedal_travel_pct,40.6);set(data.brake_pressure_bar,31.8);data.brake_light_on=true;data.brake_light_updated_at=millis();
  data.lamp_current={990,1050,550,230,540,millis(),true};
  for(int ch=0;ch<35;++ch)data.lamp_current.channels_ma[ch]=100+ch*20;
  data.paddle={1,6,1,0,9,millis(),true,false,true};
  for(int i=0;i<4;++i){data.tires[i].present=true;set(data.tires[i].pressure_bar,i==2?2.5:2.6);set(data.tires[i].temperature_c,28+i);}
  data.engaged_gear=3;data.waiting_for_gear=false;data.gear_updated_at=data.clutch_updated_at=millis();
  data.gps_receiving=true;data.gps_updated_at=millis();data.longitude="120°00'0.0\"E";data.latitude="30°00'0.0\"N";data.satellites_visible=12;data.satellites_tracked=7;
  data.hour=12;data.minute=34;data.second=56;data.year=2026;data.month=9;data.day=14;data.clock_sync_at=data.date_sync_at=millis();
  data.imu_online=data.imu_valid=data.imu_calibrated=true;data.imu_updated_at=millis();data.imu_hz=100;
  data.longitudinal_g=0.21;data.lateral_g=-0.17;data.pitch=3.6;data.roll=-2.4;data.fram_online=true;data.record_count=1024;
  recorder.trip_.session=42;recorder.trip_.seconds=1832;recorder.trip_.max_speed=108;recorder.trip_.max_rpm=4250;
  recorder.trip_.max_coolant=96;recorder.trip_.max_oil=103.5;recorder.trip_.max_boost=1.12;recorder.trip_.min_voltage=12.68;recorder.trip_.peak_g=0.64;recorder.trip_.valid_flags=127;
  recorder.historical_trip_=recorder.trip_;recorder.historical_trip_.session=41;
  recorder.review_ready_=true;recorder.review_header_={0,1,41,920000,150,100,0,0};
  for(int i=0;i<150;++i)recorder.review_[i]={uint32_t(i*100),int16_t(650*sinf(i*.12f)*expf(-powf((i-80)/35.f,2))),0,1000,0,0,1};
  model.config.trend_metric=1;model.count_=240;model.head_=240;
  for(int i=0;i<240;++i)model.samples_[i]={uint32_t(millis()-239000+i*1000),float(91+7*sin(i*.025)+2*sin(i*.17)),true};
  for(int i=0;i<36;++i){auto& point=data.motion_trail[i];point.lateral_mg=int16_t((-0.17f+(35-i)*.006f)*1000);point.longitudinal_mg=int16_t((0.21f-(35-i)*.008f)*1000);point.at=uint32_t(millis()-(36-i)*32);}
  data.motion_trail_head=36;
  ui.setPage(kLampCurrentPage);save(ui,"lamp-current-live");
  assert(ui.canvas_.readPixel(4,50)==0xBDF7&&ui.canvas_.readPixel(8,50)==0x39E7);
  data.lamp_current.channels_ma[12]=0;ui.render(true);
  assert(ui.canvas_.readPixel(8,50)==TFT_BLACK);
  data.lamp_current.channels_ma[12]=340;
  ui.setPage(kPaddleTestPage);save(ui,"paddle-down");
  assert(ui.canvas_.readPixel(6,60)==TFT_RED);
  data.paddle.down=false;data.paddle.up=true;data.paddle.raw=2;data.paddle.updated_at=millis();
  save(ui,"paddle-up");
  ui.setPage(12);model.config.g_range=1;ui.motion_peak_g_=0;ui.motion_peak_at_=0;
  for(int i=0;i<18;++i){preview_now+=40;const float phase=i*0.34f;
    data.longitudinal_g=0.10f+0.25f*sinf(phase);data.lateral_g=-0.05f+0.30f*cosf(phase*.82f);
    data.vertical_g=0.02f*sinf(phase*1.7f);data.pitch=7.5f*sinf(phase*.55f);data.roll=12.f*cosf(phase*.48f);
    data.imu_updated_at=preview_now;auto& point=data.motion_trail[data.motion_trail_head];point.lateral_mg=int16_t(data.lateral_g*1000);point.longitudinal_mg=int16_t(data.longitudinal_g*1000);point.at=preview_now;data.motion_trail_head=(data.motion_trail_head+1)%VehicleData::kMotionTrailCount;save(ui,"motion-luxe-"+std::to_string(i));
  }
  assert(ui.motion_display_hz_==100);ui.motion_display_hz_at_=preview_now;data.imu_hz=221;preview_now+=500;data.imu_updated_at=preview_now;ui.render(true);assert(ui.motion_display_hz_==100);
  preview_now+=550;data.imu_updated_at=preview_now;ui.render(true);assert(ui.motion_display_hz_==221);data.imu_hz=100;
  data.longitudinal_g=0.21;data.lateral_g=-0.17;data.vertical_g=0;data.pitch=3.6;data.roll=-2.4;data.imu_updated_at=millis();
  // Review sheets: every navigation page, recorder view and settings section
  // rendered by the same production drawing code in each of the three modes.
  const uint16_t reviewColors[]={0xF800,0xF980,0xFB00,0xFC40,0xFE60,0xFFE0,0xB7E0,0x67E0,0x07E0,0x07ED,0x07F7,0x07FF,0x061F,0x041F,0x021F,0x001F,0x301F,0x601F,0xA01F,0xF81F,0xF817,0xF80C,0xFDEB,0xFF5A,0xFFFF,0xC618,0x8410,0x4208,0x2104,0x0000};
  memcpy(data.palette,reviewColors,sizeof(reviewColors));data.palette_count=30;
  for(int variant=0;variant<3;++variant){
    const std::string prefix=variant==0?"review-bar":variant==1?"review-ring":"review-8bit";
    model.config.style=variant==2?2:1;model.config.custom_style=variant==1?1:0;
    model.config.custom_cells=3;
    model.config.custom_metrics[0]=4;model.config.custom_metrics[1]=3;model.config.custom_metrics[2]=0;
    data.v1={};ui.recorder_tab_=0;ui.recorder_open_=false;ui.settings_open_=false;ui.menu_.group_=-1;ui.menu_.row_=0;
    for(int p=0;p<kPageCount;++p){ui.setPage(p);save(ui,prefix+"-page"+(p<10?"0":"")+std::to_string(p));}
    ui.setPage(13);ui.recorder_open_=true;
    for(int tab=0;tab<4;++tab){ui.recorder_tab_=tab;ui.refreshRecorder();save(ui,prefix+"-recorder-"+std::to_string(tab));}
    ui.setPage(kSettingsPage);ui.settings_open_=true;
    ui.menu_.group_=-1;
    const int group_count=ui.menu_.rows();
    for(int group=0;group<group_count;++group){ui.menu_.group_=group;ui.menu_.row_=0;save(ui,prefix+"-settings-"+(group<10?"0":"")+std::to_string(group));}
    ui.menu_.group_=-1;ui.settings_open_=false;
    ui.setPage(kV1Page);data.v1.active=true;data.v1.connected=true;data.v1.mode='A';data.v1.mode_valid=true;
    save(ui,prefix+"-v1-standby");
    data.v1.alert=true;data.v1.band=VehicleData::V1Band::kKa;data.v1.direction=VehicleData::V1Direction::kAhead;
    data.v1.frequency_ghz=34.700f;data.v1.bogey_count=2;data.v1.strength=8;
    save(ui,prefix+"-v1-alert");data.v1={};
  }
  ui.recorder_open_=false;ui.recorder_tab_=0;ui.menu_.group_=-1;ui.settings_open_=false;
  for(int style=1;style<=2;++style){model.config.style=style;for(int p=0;p<15;++p){ui.setPage(p);save(ui,"style"+std::to_string(style)+"-page"+(p<10?"0":"")+std::to_string(p));}}
  for(int style=1;style<=2;++style){model.config.style=style;ui.setPage(1);
    set(data.battery_a,0);save(ui,"style"+std::to_string(style)+"-current-zero");
    set(data.battery_a,40);save(ui,"style"+std::to_string(style)+"-current-positive");
  }
  set(data.battery_a,-20);
  model.config.style=1;model.config.bar_color=0xB7E0;ui.setPage(0);
  set(data.coolant_c,120);set(data.oil_c,145);save(ui,"style1-light-bar-high");
  set(data.coolant_c,-20);set(data.oil_c,-20);save(ui,"style1-light-bar-low");
  ui.setPage(9);set(data.boost_bar_abs,.82f);set(data.intake_temp_c,39);save(ui,"intake-39-unit-contrast");
  set(data.coolant_c,92);set(data.oil_c,98.5);model.config.bar_color=0x147f;
  ui.setPage(13);ui.recorder_open_=true;
  for(int tab=0;tab<4;++tab){ui.recorder_tab_=tab;ui.refreshRecorder();save(ui,"recorder-tab"+std::to_string(tab));}
  ui.recorder_tab_=1;recorder.review_context_.flags=1;recorder.review_context_.seconds=14*3600+23*60+18;save(ui,"event-with-time");
  recorder.review_context_={};save(ui,"event-without-time");
  ui.recorder_tab_=3;recorder.review_notice_="已是最早保留的行程";save(ui,"trip-boundary");recorder.review_notice_="";
  model.config.style=1;ui.setPage(5);set(data.tires[2].pressure_bar,2.1);model.alarms[15].active=true;save(ui,"state-tpms-alarm");model.alarms[15].active=false;
  ui.setPage(4);set(data.speed_kph,123);model.alarms[4].active=true;save(ui,"state-speed-alarm");model.alarms[4].active=false;
  ui.setPage(9);data.boost_bar_gauge.valid=false;save(ui,"state-boost-missing");
  ui.setPage(7);data.longitude="179°59'59.9\"W";data.latitude="89°59'59.9\"S";save(ui,"state-gps-long");
  ui.setPage(14);set(data.torque_nm,500);set(data.rpm,8000);save(ui,"state-numeric-max");
  ui.setPage(kPedalPage);save(ui,"pedal-brake-page");
  model.config.style=2;set(data.pedal_position_pct,14.5f);set(data.pedal_travel_pct,0);
  set(data.brake_pressure_bar,0);save(ui,"pedal-brake-pixel");
  model.config.style=1;
  model.config.custom_style=1;ui.setPage(0);save(ui,"standard-ring-page");
  model.config.custom_style=0;
  ui.setPage(kV1Page);save(ui,"v1-entry");data.v1.active=true;data.v1.connected=true;data.v1.mode='A';data.v1.mode_valid=true;save(ui,"v1-standby");
  for(char mode : {'l','L','C','c','U','u'}){data.v1.mode=mode;save(ui,std::string("v1-mode-")+mode);}
  data.v1.alert=true;data.v1.band=VehicleData::V1Band::kKa;data.v1.direction=VehicleData::V1Direction::kAhead;data.v1.frequency_ghz=34.700f;data.v1.bogey_count=2;data.v1.strength=8;save(ui,"v1-alert");
  // Approved eight-color bars: verify all strength levels and cleared alerts.
  {
    const unsigned colors[]={0xc5dc78,0xdce56a,0xefe85d,0xf7d448,0xf2ad36,0xe97c30,0xdc482b,0xca3028};
    auto rgb565=[](unsigned c)->uint16_t{return ((c>>8)&0xf800)|((c>>5)&0x07e0)|((c>>3)&0x001f);};
    for(int strength=0;strength<=8;++strength){
      data.v1.strength=strength;ui.drawV1();
      for(int i=0;i<8;++i){
        assert(ui.canvas_.readPixel(28+i*32,190)==(i<strength?rgb565(colors[i]):0x2104));
        assert(ui.canvas_.readPixel(43+i*32,190)==0);
      }
      if(strength==0||strength==4)save(ui,"v1-strength-"+std::to_string(strength),false);
    }
    data.v1.alert=false;ui.drawV1();
    for(int i=0;i<8;++i)assert(ui.canvas_.readPixel(28+i*32,190)==0);
    data.v1.alert=true;data.v1.strength=8;
    printf("V1 color bars: levels 0-8 / colors / gaps / no-alert hiding passed\n");
  }
  ui.setPage(4);ui.setV1Takeover(true);assert(ui.currentPage()==4&&ui.v1Takeover());save(ui,"v1-auto-takeover");ui.setV1Takeover(false);assert(ui.currentPage()==4);data.v1={};
  ui.setPage(12);data.imu_valid=false;save(ui,"state-imu-stale");
  ui.setPage(13);ui.recorder_tab_=0;data.fram_online=false;save(ui,"state-recorder-offline");
  ui.setPage(6);data.clutch_pressed=true;save(ui,"state-clutch");data.clutch_pressed=false;
  ui.setPage(10);data.hour=data.minute=data.second=0;save(ui,"state-clock-wide");
  ui.setPage(6);
  set(data.rpm,4650);model.alarms[3].active=true;save(ui,"state-rpm-alarm-on");preview_now+=125;save(ui,"state-rpm-alarm-off");model.alarms[3].active=false;
  set(data.speed_kph,0);ui.setPage(kSettingsPage);ui.settings_open_=true;ui.menu_.group_=1;
  const uint16_t colors[]={0xF800,0xF980,0xFB00,0xFC40,0xFE60,0xFFE0,0xB7E0,0x67E0,0x07E0,0x07ED,0x07F7,0x07FF,0x061F,0x041F,0x021F,0x001F,0x301F,0x601F,0xA01F,0xF81F,0xF817,0xF80C,0xFDEB,0xFF5A,0xFFFF,0xC618,0x8410,0x4208,0x2104,0x0000};
  memcpy(data.palette,colors,sizeof(colors));data.palette_count=30;ui.menu_.palette_cursor_=12;ui.menu_.confirm();
  assert(model.config.palette_slot==13&&model.config.bar_color==colors[12]);save(ui,"settings-palette30");
  // Actual touch handlers: select final black swatch, ignore the inter-cell gap.
  ui.menu_.tap(445,190);assert(model.config.palette_slot==30&&model.config.bar_color==0);
  ui.menu_.tap(54,80);assert(model.config.palette_slot==30);
  ui.menu_.palette_cursor_=29;ui.menu_.navigate(1);assert(ui.menu_.palette_cursor_==30);
  ui.menu_.navigate(1);ui.menu_.confirm();assert(model.request_palette);model.request_palette=false;
  set(data.speed_kph,30);ui.menu_.palette_cursor_=0;ui.menu_.confirm();assert(model.config.palette_slot==1);
  set(data.speed_kph,0);model.notice="";data.palette_count=10;ui.menu_.palette_cursor_=4;ui.menu_.confirm();assert(model.config.palette_slot==5);save(ui,"settings-palette10");
  data.palette_count=0;model.notice="";save(ui,"settings-palette-empty");
  printf("Palette navigation / touch / gap / read assertions passed\n");
  // Numeric changes are immediate: no rolling transition or intermediate
  // frame may remain after changing 12.1 to 12.0.
  auto prefix_hash=[&](int left,int right){uint32_t hash=2166136261u;for(int y=35;y<187;++y)for(int x=left;x<right;++x)hash=(hash^ui.canvas_.readPixel(x,y))*16777619u;return hash;};
  ui.rolling_numbers_[7].reset();preview_now=500000;ui.canvas_.fillScreen(TFT_BLACK);
  ui.drawRollingText(7,"12.1",240,111,&ui_fonts::custom64,TFT_WHITE,80,35,320,152,lgfx::textdatum_t::middle_center);
  ui.canvas_.setFont(&ui_fonts::custom64);const int number_left=240-ui.canvas_.textWidth("12.0")/2;
  const int prefix_right=number_left+ui.canvas_.textWidth("12.");const uint32_t stable_hash=prefix_hash(number_left,prefix_right);
  save(ui,"digit-change-before",false);
  preview_now+=100;ui.drawRollingText(7,"12.0",240,111,&ui_fonts::custom64,TFT_WHITE,80,35,320,152,lgfx::textdatum_t::middle_center);
  assert(!ui.rolling_numbers_[7].rolling);save(ui,"digit-change-immediate",false);
  preview_now+=16;ui.canvas_.fillScreen(TFT_BLACK);
  ui.drawRollingText(7,"12.0",240,111,&ui_fonts::custom64,TFT_WHITE,80,35,320,152,lgfx::textdatum_t::middle_center);
  assert(prefix_hash(number_left,prefix_right)==stable_hash);save(ui,"digit-change-stable",false);
  renderCustomChecks(ui,model,data);
  checkBootPainter();
  checkControls(ui,model,data);
  checkPixelUi(ui,model,data);
  return 0;
}
