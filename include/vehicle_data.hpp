#pragma once

#include <Arduino.h>

struct LiveValue {
  float value = 0.0f;
  uint32_t updated_at = 0;
  bool valid = false;

  void set(float next, uint32_t now) {
    value = next;
    updated_at = now;
    valid = true;
  }

  bool fresh(uint32_t now, uint32_t timeout_ms = 5000) const {
    return valid && (now - updated_at) <= timeout_ms;
  }
};

struct TireData {
  LiveValue pressure_bar;
  LiveValue temperature_c;
  uint32_t sensor_id = 0;
  uint8_t brand = 0;
  uint16_t source_did = 0;
  bool present = false;
};

struct VehicleData {
  struct MotionTrailPoint {
    int16_t lateral_mg = 0, longitudinal_mg = 0;
    uint32_t at = 0;
  };
  static constexpr uint8_t kMotionTrailCount = 72;
  struct ObdLinkState {
    bool paused=false,scanning=false,connected=false,ready=false;
    uint32_t notifications=0,last_rx_at=0,reconnects=0;
    uint32_t elm_errors=0,last_command_ms=0,max_command_ms=0;
    uint32_t can_frames=0,single_frames=0,first_frames=0,consecutive_frames=0;
    uint32_t connect_attempts=0,connect_failures=0,last_connect_ms=0,max_connect_ms=0;
    uint8_t retry_level=0;
    char target_name[24]="",target_address[18]="",profile[16]="";
    char status[32]="WIRED";
  } obd_link;
  static constexpr uint8_t kEcuDiagnosticCount = 7;
  struct EcuDiagnostic {
    EcuDiagnostic(uint32_t request=0,uint32_t response=0)
        :request_id(request),response_id(response){}
    uint32_t request_id = 0, response_id = 0;
    uint32_t requests = 0, successes = 0, timeouts = 0;
    uint32_t busy = 0, pending = 0;
    uint32_t backoff_until = 0;
    uint8_t busy_streak = 0;
  };
  enum class V1Band : uint8_t { kNone, kX, kK, kKa, kLaser };
  enum class V1Direction : uint8_t { kNone, kAhead, kBeside, kBehind };
  struct V1State {
    bool active=false,scanning=false,connected=false,alert=false,muted=false;
    V1Band band=V1Band::kNone;
    V1Direction direction=V1Direction::kNone;
    float frequency_ghz=0;
    uint8_t bogey_count=0,strength=0,display_strength=0;
    uint8_t display_image1=0,display_image2=0;
    char mode='-';
    bool mode_valid=false;
    uint32_t display_packets=0,last_display_at=0;
    uint32_t packets=0,last_packet_at=0;
    uint32_t notifications=0,last_notification_at=0;
    uint32_t mute_requests=0,unmute_requests=0,last_mute_at=0;
    uint8_t last_notification_len=0,last_notification_head[8]={};
    char status[24]="V1 READY";
  } v1;
  struct PressureDiagnostic {
    uint32_t requests=0, responses=0, timeouts=0, pending=0;
    uint32_t requested_at=0, latency_ms=0;
    uint16_t raw=0;
    uint8_t last_nrc=0;
  } pressure_diagnostics[2];  // actual charge pressure, ambient pressure
  LiveValue torque_nm;
  LiveValue coolant_c;
  LiveValue oil_c;
  LiveValue generator_load_pct;
  LiveValue rpm;
  LiveValue speed_kph;
  LiveValue battery_v;
  LiveValue battery_a;
  LiveValue battery_temp_c;
  LiveValue boost_bar_abs;
  LiveValue ambient_pressure_bar_abs;
  LiveValue boost_bar_gauge;
  LiveValue intake_temp_c;
  LiveValue humidity_pct;
  LiveValue windshield_temp_c;
  LiveValue brightness_pct;
  uint8_t brightness_raw = 0;
  // 5F Terminal 58xs (DID 0x02C1): observed 0 when sidelights are off.
  uint8_t switch_illumination_raw = 0;
  bool switch_illumination_valid = false;
  uint32_t switch_illumination_updated_at = 0;
  LiveValue pedal_position_pct;
  LiveValue pedal_position2_pct;
  LiveValue pedal_travel_pct;
  LiveValue brake_pressure_bar;
  bool brake_light_on=false;
  uint32_t brake_light_updated_at=0;

  TireData tires[4];  // LF, RF, LR, RR

  int8_t selected_gear = 0;
  int8_t engaged_gear = 0;
  bool clutch_pressed = false;
  uint32_t gear_updated_at = 0;
  uint32_t clutch_updated_at = 0;
  bool waiting_for_gear = true;

  bool gps_receiving = false;
  uint8_t satellites_visible = 0;
  uint8_t satellites_tracked = 0;
  String longitude;
  String latitude;
  uint32_t gps_updated_at = 0;

  uint8_t hour = 0;
  uint8_t minute = 0;
  uint8_t second = 0;
  uint16_t year = 0;
  uint8_t month = 0;
  uint8_t day = 0;
  uint32_t clock_sync_at = 0;
  uint32_t date_sync_at = 0;

  float diag_load_pct = 0.0f;
  bool can_online = false;
  uint32_t uds_ok = 0;
  uint32_t uds_timeout = 0;
  uint32_t uds_error = 0;
  uint32_t uds_requests = 0, nrc_pending = 0, nrc_busy = 0, invalid_data = 0;
  uint32_t bus_errors = 0, bus_recoveries = 0, can_rx_missed = 0, can_rx_overrun = 0, load_updated_at = 0;
  EcuDiagnostic ecu_diagnostics[kEcuDiagnosticCount] = {
      {0x7E0, 0x7E8}, {0x710, 0x77A}, {0x714, 0x77E},
      {0x70B, 0x775}, {0x773, 0x7DD}, {0x70E, 0x778},
      {0x713, 0x77D}};
  uint8_t connected_ecus = 0;
  uint16_t palette[30] = {};
  uint8_t palette_count = 0;
  bool palette_changed = false, palette_busy = false;
  struct Dtc { uint16_t code; uint8_t status; uint8_t ecu; } dtcs[64] = {};
  uint8_t dtc_count = 0, dtc_completed = 0, dtc_failed = 0;
  bool dtc_busy = false, dtc_truncated = false;
  bool imu_online = false, imu_valid = false, imu_calibrated = false, imu_interference = false;
  float longitudinal_g = 0, lateral_g = 0, vertical_g = 0, pitch = 0, roll = 0, imu_temperature = 0;
  MotionTrailPoint motion_trail[kMotionTrailCount] = {};
  uint8_t motion_trail_head = 0;
  uint32_t motion_trail_at = 0;
  uint32_t imu_updated_at = 0, imu_samples = 0, imu_errors = 0, fifo_overruns = 0;
  uint16_t fifo_level = 0;
  float imu_hz = 0, frame_ms = 0, fps = 0;
  uint32_t ui_draw_us=0,ui_push_us=0,ui_draw_max_us=0,ui_push_max_us=0;
  uint32_t heap_free=0,heap_min=0,heap_largest=0,psram_free=0,psram_total=0;
  uint32_t render_count=0,static_builds=0,static_reuses=0;
  bool wifi_online=false,fram_writes_paused=false,ble_paused_for_wifi=false;
  uint16_t wifi_remaining_seconds=0;
  String wifi_ssid,wifi_password,wifi_address,wifi_notice;
  uint8_t wifi_copy_percent=0;
  bool fram_online = false;
  uint32_t fram_errors = 0, record_count = 0;
  static constexpr uint8_t kLampTestModeCount=3;
  uint8_t lamp_toggle_requests=0,lamp_test_mask=0,lamp_release_mask=0;
  struct LampTiming {
    uint16_t on_ms=63,return_ms=62;
  } lamp_timing[kLampTestModeCount];
  struct LampTestState {
    uint32_t responses=0,cycles=0,last_ms=0;
    uint32_t on_latency_ms=0,return_latency_ms=0;
    uint32_t actual_period_ms=0,last_on_ack_at=0;
    uint16_t effective_hz_x100=0;
    uint8_t nrc=0;
    bool commanded_on=false;
    const char* status="IDLE";
  } lamp_test[kLampTestModeCount];
  struct LampCurrentState {
    uint16_t lnl_ma=0,rnl_ma=0,lb_ma=0,mb_ma=0,rb_ma=0;
    uint32_t updated_at=0;
    bool valid=false;
    uint16_t channels_ma[35]={};
  } lamp_current;
  struct PaddleState {
    uint8_t raw=0,counter=0,mfl_trigger=0,brand=0,model=0;
    uint32_t updated_at=0;
    bool down=false,up=false,valid=false;
  } paddle;
};
