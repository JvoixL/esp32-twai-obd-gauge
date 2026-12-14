#include <Arduino.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <nvs.h>
#include <algorithm>
#include "board_pins.hpp"
#include "backlight.hpp"
#include "brightness_control.hpp"
#include "boot_animation.hpp"
#include "buzzer.hpp"
#include "display_device.hpp"
#include "encoder_input.hpp"
#include "gauge_ui.hpp"
#include "motion_sensor.hpp"
#include "touch_input.hpp"
#include "uds_client.hpp"
#include "wifi_record_server.hpp"
#include "v1_ble_client.hpp"
#include "v1_popup_policy.hpp"
#include "ble_runtime.hpp"

namespace {
DisplayDevice display;
Backlight backlight;
AutoBrightness auto_brightness;
VehicleData vehicle;
GaugeModel model(vehicle);
DriveRecorder recorder(model);
WifiRecordServer record_web(model,recorder);
V1BleClient v1(vehicle);
MotionSensor motion(model);
EncoderInput encoder(board::kEncoderA,board::kEncoderB,board::kEncoderButton);
Buzzer buzzer(board::kBuzzer);
GaugeUi ui(display,model,recorder);
UdsClient uds(model);
TouchInput touch;
lgfx::LGFX_Sprite boot(&display);
boot_animation::Painter boot_painter;
uint32_t boot_second_at=0,boot_second_frames=0,boot_second_render_us=0;
uint32_t boot_second_last_frame=0,boot_second_max_gap=0,boot_second_jank=0;
uint32_t boot_at=0,boot_frame=0,last_diagnostic=0,last_brightness=0;
V1PopupPolicy v1_popup;
uint8_t brightness=180,brightness_target=180,rotation=0;
uint8_t encoder_test_phases=0;
bool boot_done=false,ui_ready=false,touch_online=false,wifi_isolated=false;
bool v1_previous_alert=false,v1_auto_below=false;
bool v1_mute_pending=false,v1_press_consumed=false;
uint32_t v1_auto_signature=0;
uint32_t imu_us=0,ui_us=0,uds_us=0,record_us=0;

void clearObsoleteDiagnosticNvs(){
  nvs_handle_t handle=0;size_t bytes=0;
  if(nvs_open("ble-diag",NVS_READONLY,&handle)!=ESP_OK)return;
  const esp_err_t found=nvs_get_blob(handle,"ring-v1",nullptr,&bytes);nvs_close(handle);
  if(found!=ESP_OK)return;
  if(nvs_open("ble-diag",NVS_READWRITE,&handle)!=ESP_OK)return;
  const esp_err_t erased=nvs_erase_key(handle,"ring-v1");
  const esp_err_t committed=erased==ESP_OK?nvs_commit(handle):erased;nvs_close(handle);
  Serial.printf("NVS_CLEANUP namespace=ble-diag key=ring-v1 bytes=%u ok=%u\n",
                unsigned(bytes),committed==ESP_OK);
}

bool updateBoot(){
  if(boot_done)return false;const uint32_t now=millis(),elapsed=now-boot_at;
  if(elapsed>=boot_animation::kTotalMs){
    if(Serial&&boot_second_frames)Serial.printf("BOOT_SECOND duration_ms=%lu frames=%lu fps=%.1f avg_render_us=%lu max_gap_ms=%lu jank=%lu\n",(unsigned long)(now-boot_second_at),(unsigned long)boot_second_frames,boot_second_frames*1000.f/(now-boot_second_at),(unsigned long)(boot_second_render_us/boot_second_frames),(unsigned long)boot_second_max_gap,(unsigned long)boot_second_jank);
    boot_painter.release();boot.deleteSprite();display.fillScreen(TFT_BLACK);boot_done=true;motion.setSuspended(false);return false;
  }
  if(now-boot_frame<16)return true;boot_frame=now;
  const uint32_t started=micros();boot_painter.render(boot,elapsed);
  if(elapsed>=boot_animation::kFirstMs){if(!boot_second_at)boot_second_at=now;if(boot_second_last_frame){const uint32_t gap=now-boot_second_last_frame;boot_second_max_gap=std::max(boot_second_max_gap,gap);if(gap>34)++boot_second_jank;}boot_second_last_frame=now;++boot_second_frames;boot_second_render_us+=micros()-started;}
  boot.pushSprite((profile::kWidth-boot.width())/2,(profile::kHeight-boot.height())/2);return true;
}
void updateBrightness(){
  if(!boot_done)return;const auto& c=model.config;const uint32_t now=millis();if(now-last_brightness<30)return;last_brightness=now;
  brightness_target=auto_brightness.target(c.auto_brightness,c.brightness,
    c.brightness_min,c.brightness_max,vehicle.brightness_pct);
  if(brightness<brightness_target)++brightness;
  else if(brightness>brightness_target)--brightness;
  backlight.setBrightness(brightness);
}
void diagnostics(){
  if(!Serial)return;
  while(Serial.available()){const int c=Serial.read();if(c=='s')last_diagnostic=0;else if(c=='h'){encoder_test_phases=2;encoder.setPhases(2);last_diagnostic=0;}else if(c=='f'){encoder_test_phases=4;encoder.setPhases(4);last_diagnostic=0;}else if(c=='z'){encoder_test_phases=0;encoder.setPhases(model.config.encoder_phases);encoder.resetDiagnostics();last_diagnostic=0;}else if(c=='c')model.calibrate_imu=true;else if(c=='e')recorder.trigger(101);else if(c=='v')recorder.reviewEvent(0);else if(c=='>')ui.navigate(1);else if(c=='<')ui.navigate(-1);else if(c=='!')ui.confirm();else if(c=='^')ui.back();else if(c>='0'&&c<='9')ui.setPage(c-'0');else if(c=='g')ui.setPage(12);else if(c=='r')ui.setPage(13);else if(c=='m')ui.setPage(kSettingsPage);else if(c=='u')ui.setPage(kCustomPage);}
  const uint32_t now=millis();if(last_diagnostic&&now-last_diagnostic<2000)return;last_diagnostic=now;
  Serial.printf("STATUS version=%s uptime=%lu page=%u touch=%u/%u imu=%u calibrated=%u valid=%u hz=%.1f temp=%.1f samples=%lu imu_err=%lu fifo_over=%lu fram=%u records=%lu fram_err=%lu can=%u uds_req=%lu uds_ok=%lu timeout=%lu busy=%lu pending=%lu invalid=%lu fps=%.1f heap=%u psram=%u\n",kFirmwareVersion,(unsigned long)now,ui.currentPage(),touch_online,model.config.touch,vehicle.imu_online,vehicle.imu_calibrated,vehicle.imu_valid,vehicle.imu_hz,vehicle.imu_temperature,(unsigned long)vehicle.imu_samples,(unsigned long)vehicle.imu_errors,(unsigned long)vehicle.fifo_overruns,vehicle.fram_online,(unsigned long)vehicle.record_count,(unsigned long)vehicle.fram_errors,vehicle.can_online,(unsigned long)vehicle.uds_requests,(unsigned long)vehicle.uds_ok,(unsigned long)vehicle.uds_timeout,(unsigned long)vehicle.nrc_busy,(unsigned long)vehicle.nrc_pending,(unsigned long)vehicle.invalid_data,vehicle.fps,ESP.getFreeHeap(),ESP.getFreePsram());
  Serial.printf("CAN_RX queue=32 missed=%lu overrun=%lu\n",
    (unsigned long)vehicle.can_rx_missed,(unsigned long)vehicle.can_rx_overrun);
  for(uint8_t i=0;i<VehicleData::kEcuDiagnosticCount;++i){const auto& e=vehicle.ecu_diagnostics[i];const uint32_t backoff=int32_t(e.backoff_until-now)>0?e.backoff_until-now:0;
    Serial.printf("ECU_DIAG req_id=%03lX resp_id=%03lX requests=%lu success=%lu timeout=%lu busy21=%lu pending78=%lu streak=%u backoff_ms=%lu\n",(unsigned long)e.request_id,(unsigned long)e.response_id,(unsigned long)e.requests,(unsigned long)e.successes,(unsigned long)e.timeouts,(unsigned long)e.busy,(unsigned long)e.pending,e.busy_streak,(unsigned long)backoff);
  }
  Serial.printf("BRIGHTNESS auto=%u source=%u raw=%u pct=%.2f age_ms=%lu filtered=%.2f target=%u applied=%u aw_level=%u\n",
    model.config.auto_brightness,auto_brightness.usingVehicle(),vehicle.brightness_raw,
    vehicle.brightness_pct.value,
    vehicle.brightness_pct.valid?(unsigned long)(now-vehicle.brightness_pct.updated_at):0ul,
    auto_brightness.filteredPercent(),brightness_target,brightness,backlight.level());
  const uint32_t light_age=vehicle.switch_illumination_valid?
    now-vehicle.switch_illumination_updated_at:0;
  Serial.printf("V1_LIGHT source=5F_02C1 valid=%u raw=%u age_ms=%lu flash_hz=%u\n",
    vehicle.switch_illumination_valid,vehicle.switch_illumination_raw,
    (unsigned long)light_age,ui.v1FlashHz());
  Serial.printf("PEDALS accel=%.1f accel2=%.1f travel=%.1f brake=%.2f switch=%u | V1 active=%u connected=%u notify=%lu packets=%lu alert=%u muted=%u mute_req=%lu unmute_req=%lu takeover=%u status=%s\n",vehicle.pedal_position_pct.value,vehicle.pedal_position2_pct.value,vehicle.pedal_travel_pct.value,vehicle.brake_pressure_bar.value,vehicle.brake_light_on,vehicle.v1.active,vehicle.v1.connected,(unsigned long)vehicle.v1.notifications,(unsigned long)vehicle.v1.packets,vehicle.v1.alert,vehicle.v1.muted,(unsigned long)vehicle.v1.mute_requests,(unsigned long)vehicle.v1.unmute_requests,ui.v1Takeover(),vehicle.v1.status);
  if(vehicle.v1.active)Serial.printf("V1_RX age_ms=%lu len=%u head=%02X%02X%02X%02X%02X%02X%02X%02X\n",
    (unsigned long)(now-vehicle.v1.last_notification_at),vehicle.v1.last_notification_len,
    vehicle.v1.last_notification_head[0],vehicle.v1.last_notification_head[1],
    vehicle.v1.last_notification_head[2],vehicle.v1.last_notification_head[3],
    vehicle.v1.last_notification_head[4],vehicle.v1.last_notification_head[5],
    vehicle.v1.last_notification_head[6],vehicle.v1.last_notification_head[7]);
  if(model.notice.length())Serial.println("NOTICE "+model.notice);
  const auto enc=encoder.status();
  Serial.printf("ENCODER mode=%u A=%u B=%u edgesA=%lu edgesB=%lu invalid=%lu positive=%lu negative=%lu partial=%d pending=%d overflow=%lu button=%u\n",enc.decoder.phases,(enc.pins>>1)&1,enc.pins&1,(unsigned long)enc.decoder.a_edges,(unsigned long)enc.decoder.b_edges,(unsigned long)enc.decoder.invalid,(unsigned long)enc.decoder.positive,(unsigned long)enc.decoder.negative,int(enc.decoder.partial),int(enc.pending),(unsigned long)enc.overflow,digitalRead(board::kEncoderButton));
  for(int i=0;i<2;++i){const auto& p=vehicle.pressure_diagnostics[i];const auto& value=i==0?vehicle.boost_bar_abs:vehicle.ambient_pressure_bar_abs;
    Serial.printf("BOOST_SOURCE did=%04X request=%lu response=%lu fail=%lu pending=%lu nrc=%02X raw=%04X bar_abs=%.4f valid=%u age_ms=%lu latency_ms=%lu\n",i==0?0x11F0:0x1509,(unsigned long)p.requests,(unsigned long)p.responses,(unsigned long)p.timeouts,(unsigned long)p.pending,p.last_nrc,p.raw,value.value,value.valid,(unsigned long)(now-value.updated_at),(unsigned long)p.latency_ms);
  }
  const char* obd_source=model.config.data_source==0?"wired":model.config.data_source==1?"ble":"wifi";
  Serial.printf("OBD_SOURCE selected=%s paused=%u connected=%u ready=%u scans=%u notify=%lu frames=%lu sf=%lu ff=%lu cf=%lu elm_err=%lu cmd_ms=%lu max_cmd_ms=%lu attempts=%lu failures=%lu connect_ms=%lu max_ms=%lu retry=%u target=%s/%s profile=%s status=%s\n",obd_source,uds.paused(),vehicle.obd_link.connected,vehicle.obd_link.ready,vehicle.obd_link.scanning,(unsigned long)vehicle.obd_link.notifications,(unsigned long)vehicle.obd_link.can_frames,(unsigned long)vehicle.obd_link.single_frames,(unsigned long)vehicle.obd_link.first_frames,(unsigned long)vehicle.obd_link.consecutive_frames,(unsigned long)vehicle.obd_link.elm_errors,(unsigned long)vehicle.obd_link.last_command_ms,(unsigned long)vehicle.obd_link.max_command_ms,(unsigned long)vehicle.obd_link.connect_attempts,(unsigned long)vehicle.obd_link.connect_failures,(unsigned long)vehicle.obd_link.last_connect_ms,(unsigned long)vehicle.obd_link.max_connect_ms,vehicle.obd_link.retry_level,vehicle.obd_link.target_name,vehicle.obd_link.target_address,vehicle.obd_link.profile,vehicle.obd_link.status);
  Serial.printf("UI_TIMING draw_us=%lu push_us=%lu draw_max_us=%lu push_max_us=%lu frame_ms=%.1f te_sync=%u te_timeout=%lu\n",(unsigned long)vehicle.ui_draw_us,(unsigned long)vehicle.ui_push_us,(unsigned long)vehicle.ui_draw_max_us,(unsigned long)vehicle.ui_push_max_us,vehicle.frame_ms,display.tearingSyncEnabled(),(unsigned long)display.tearingSyncTimeouts());
  Serial.printf("CONFIG style=%u touch=%u flip=%u source=%u v1_mute_kph=%u preview=%u checksum=%lu menu_open=%u %s\n",model.config.style,model.config.touch,model.config.screen_flip,model.config.data_source,model.config.v1_low_speed_mute_kph,model.screen_preview,(unsigned long)model.config.checksum,ui.settingsOpen(),ui.menuDebug().c_str());
  Serial.printf("CUSTOM cells=%u style=%u metrics=%u,%u,%u,%u schema=%lu\n",model.config.custom_cells,model.config.custom_style,model.config.custom_metrics[0],model.config.custom_metrics[1],model.config.custom_metrics[2],model.config.custom_metrics[3],(unsigned long)model.config.schema);
  if(recorder.eventReady()){const auto& h=recorder.reviewedEvent();const auto* p=recorder.reviewedPoints();Serial.printf("EVENT_CRC_OK session=%lu count=%u duration_ms=%lu reason=%u\n",(unsigned long)h.session,h.count,(unsigned long)(p[h.count-1].at-p[0].at),h.reason);}
  Serial.printf("TIMING imu=%lu ui=%lu uds=%lu record=%lu us bus=%luHz G=%.3f/%.3f/%.3f pitch=%.2f roll=%.2f events=%u review=%u\n",(unsigned long)imu_us,(unsigned long)ui_us,(unsigned long)uds_us,(unsigned long)record_us,(unsigned long)Wire.getClock(),vehicle.longitudinal_g,vehicle.lateral_g,vehicle.vertical_g,vehicle.pitch,vehicle.roll,recorder.eventCount(),recorder.eventReady());
}

uint32_t v1AlertSignature(){
  const auto& s=vehicle.v1;
  const uint32_t mhz=uint32_t(std::max(0.0f,s.frequency_ghz)*1000.0f+0.5f);
  return (uint32_t(s.bogey_count)<<28)^(uint32_t(s.band)<<24)^(uint32_t(s.direction)<<20)^mhz;
}

void enterWifiIsolation(){
  if(wifi_isolated)return;
  uds.setPaused(true);v1.deactivate();motion.setSuspended(true);motion.update(false);ui.setV1Takeover(false);
  v1_popup.reset();v1_mute_pending=false;
  v1_previous_alert=v1_auto_below=false;v1_auto_signature=0;wifi_isolated=true;
}

void leaveWifiIsolation(){
  if(!wifi_isolated)return;
  ble_runtime::begin();motion.setSuspended(false);uds.setPaused(false);wifi_isolated=false;
}

void updateV1Policy(){
  if(vehicle.wifi_online||wifi_isolated)return;
  const uint32_t now=millis();
  if(!v1.active()){
    // BLE ELM and V1 share the BLE scanner, so BLE ELM gets the first attempt.
    // Wired and Wi-Fi ELM do not contend with V1 and may start it immediately.
    const bool ble_elm_ready_or_retried=model.config.data_source!=1||vehicle.obd_link.ready||
                          vehicle.obd_link.retry_level>0;
    if(ble_elm_ready_or_retried)v1.activate();
  }
  v1.update();
  const bool alert=vehicle.v1.connected&&vehicle.v1.alert;
  if(alert&&!v1_previous_alert){v1_auto_signature=0;v1_auto_below=false;}
  if(alert){
    ui.setV1Takeover(v1_popup.show(true,now));
    const uint8_t threshold=model.config.v1_low_speed_mute_kph;
    const bool speed_valid=vehicle.speed_kph.fresh(now,5000);
    const bool below=threshold&&speed_valid&&vehicle.speed_kph.value<float(threshold);
    const bool above=threshold&&speed_valid&&vehicle.speed_kph.value>=float(threshold+2);
    const uint32_t signature=v1AlertSignature();
    if(below){
      if(!v1_auto_below||signature!=v1_auto_signature){if(v1.muteCurrentAlert())v1_auto_signature=signature;}
      v1_auto_below=true;
    }else if(above&&v1_auto_below&&!v1_popup.suppressed(now)){
      // Retain the latch when the BLE write cannot be delivered so a later
      // loop retries instead of silently leaving the current alert muted.
      if(v1.unmuteCurrentAlert())v1_auto_below=false;
    }
  }else{
    ui.setV1Takeover(false);v1_popup.show(false,now);v1_auto_signature=0;v1_auto_below=false;
  }
  v1_previous_alert=alert;
}
void dismissV1(uint32_t at){
  v1_popup.dismiss(at);ui.setV1Takeover(false);
  v1_mute_pending=!v1.muteCurrentAlert();
  buzzer.click();
}
}
void setup(){
  Serial.begin(115200);
  clearObsoleteDiagnosticNvs();
  encoder.begin();buzzer.begin();model.begin();display.init();display.enableTearingSync();rotation=model.config.screen_flip;display.setRotation(rotation?3:1);backlight.begin();display.fillScreen(TFT_BLACK);
  brightness=model.config.brightness;backlight.setBrightness(brightness);ui_ready=ui.begin();
  touch_online=touch.begin();touch.setEnabled(model.config.touch);touch.setFlip(rotation);
  Wire.begin(board::kTouchSda,board::kTouchScl);Wire.setClock(400000);Wire.setTimeOut(20);
  motion.setRecorder(&recorder);motion.begin();recorder.begin();
  ble_runtime::begin();uds.begin(board::kCanTx,board::kCanRx);
  boot.setColorDepth(16);boot.setPsram(profile::kLargeDisplay);if(!boot.createSprite(profile::kLargeDisplay?336:224,profile::kLargeDisplay?132:96))boot_done=true;else {motion.setSuspended(true);motion.update(false);}
  boot_at=millis();
  if(!ui_ready){display.setTextColor(TFT_RED);display.drawString("UI MEMORY ERROR",10,10);boot_done=true;}
}
void loop(){
  buzzer.configure(model.config.volume,model.config.operation_sound,
                   model.config.alarm_sound,model.config.operation_sound_ms);
  encoder.setPhases(encoder_test_phases?encoder_test_phases:model.config.encoder_phases);
  // Drain a bounded group of queued detents before the one UI render below.
  // Fast turns then skip costly intermediate full-screen page pushes.
  bool rotated=false;
  const uint8_t max_steps=ui.v1Takeover()||ui.canBatchPageNavigation()?8:1;
  for(uint8_t i=0;i<max_steps;++i){
    const int8_t direction=encoder.pollRotation();if(!direction)break;
    if(ui.v1Takeover())continue;
    ui.navigateEncoder(model.config.encoder_reverse?-direction:direction,encoder.multiplier());
    rotated=true;
  }
  if(rotated)buzzer.click();
  // Process the press edge before the next full-screen render.
  for(uint8_t i=0;i<8;++i){
    const uint8_t button=encoder.pollButton();if(!button)break;
    const uint32_t at=encoder.buttonEventAt();
    if(button==3){
      v1_press_consumed=vehicle.v1.alert||ui.v1Takeover();
      if(v1_press_consumed)dismissV1(at);
    }else if(button==2){if(!v1_press_consumed){ui.back();buzzer.click();}}
    else if(button==1){
      if(!v1_press_consumed){ui.confirm();buzzer.click();}
      v1_press_consumed=false;
    }
  }
  touch.setEnabled(model.config.touch);touch.setFlip(model.config.screen_flip);touch.setRequireLongBack(ui.v1Takeover());
  const auto event=touch.poll();switch(event.gesture){
    case TouchGesture::kSwipeLeft:ui.touchSwipe(1);buzzer.click();break;
    case TouchGesture::kSwipeRight:ui.touchSwipe(-1);buzzer.click();break;
    case TouchGesture::kDragVertical:ui.touchDrag(event.delta_y,false);break;
    case TouchGesture::kDragEnd:ui.touchDrag(0,true);break;
    case TouchGesture::kTap:
      if(vehicle.v1.alert||ui.v1Takeover())dismissV1(millis());
      else{ui.touchTap(event.x,event.y);buzzer.click();}
      break;
    case TouchGesture::kBack:ui.back();buzzer.click();break;
    case TouchGesture::kRecover:model.config.touch=1;model.save();model.notice="触屏已恢复";ui.setPage(kSettingsPage);buzzer.click();break;
    default:break;
  }
  if(model.toggle_wifi&&!vehicle.wifi_online)enterWifiIsolation();
  record_web.update();
  if(vehicle.wifi_online&&!wifi_isolated)enterWifiIsolation();
  else if(!vehicle.wifi_online&&wifi_isolated)leaveWifiIsolation();
  uint32_t started=micros();uds.update(ui.v1Takeover()&&isLampTestPage(ui.currentPage())?kV1Page:ui.currentPage());uds_us=micros()-started;
  updateV1Policy();
  buzzer.update();started=micros();motion.update(buzzer.busy());imu_us=micros()-started;model.tick(ui.currentPage()==11);started=micros();recorder.update();record_us=micros()-started;
  if(model.sound_events){bool critical=false;for(int i=0;i<kMetricCount;++i)if((model.sound_events&(1u<<i))&&kMetrics[i].severity>1)critical=true;if(critical)buzzer.alertDouble();else buzzer.alertOnce();model.sound_events=0;}
  if(model.sound_test){model.sound_test=false;if(model.sound_test_double)buzzer.alertDouble();else buzzer.alertOnce();}
  ui.tick();if(rotation!=model.config.screen_flip){rotation=model.config.screen_flip;display.setRotation(rotation?3:1);}
  static uint32_t resources_at=0;
  if(millis()-resources_at>=1000){resources_at=millis();const uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    vehicle.heap_free=heap_caps_get_free_size(caps);vehicle.heap_min=heap_caps_get_minimum_free_size(caps);vehicle.heap_largest=heap_caps_get_largest_free_block(caps);
    vehicle.psram_free=ESP.getFreePsram();vehicle.psram_total=ESP.getPsramSize();
  }
  updateBrightness();started=micros();if(!updateBoot()&&ui_ready)ui.render();ui_us=micros()-started;
  if(v1_mute_pending){
    if(!vehicle.v1.alert||v1.muteCurrentAlert())v1_mute_pending=false;
  }
  if(boot_done)diagnostics();delay(1);
}
