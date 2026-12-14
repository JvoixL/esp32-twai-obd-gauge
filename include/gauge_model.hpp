#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "vehicle_data.hpp"

constexpr uint8_t kCustomPage = 15;
constexpr uint8_t kDataPages = 16;  // + TREND, G-METER, RECORDER, TORQUE.
constexpr uint8_t kPedalPage = 16;
constexpr uint8_t kSettingsPage = 17;
constexpr uint8_t kV1Page = 18;
constexpr uint8_t kLampTestPage = 19;
constexpr uint8_t kReverseLampTestPage = 20;
constexpr uint8_t kFrontFogTestPage = 21;
constexpr uint8_t kLampCurrentPage = 22;
constexpr uint8_t kPaddleTestPage = 23;
constexpr uint8_t kPageCount = 24;
constexpr bool isLampTestPage(uint8_t page) {
  return page >= kLampTestPage && page <= kFrontFogTestPage;
}
constexpr uint8_t kMetricCount = 23;
constexpr uint8_t kTrendMetricCount = 32;
constexpr const char* kFirmwareVersion = "0.3.72-public";

struct MetricSpec {
  const char* name;
  const char* chinese;
  const char* unit;
  float minimum, maximum, low, high, step, hysteresis;
  uint8_t page, decimals, severity;
  bool low_limit, high_limit;
  uint32_t fresh_ms;
};
extern const MetricSpec kMetrics[kMetricCount];
extern const MetricSpec kTrendExtraMetrics[kTrendMetricCount-kMetricCount];
extern const char* const kPageNames[kDataPages];
extern const uint16_t kTimeDivSeconds[8];
extern const uint32_t kRecordIntervals[8];

struct AlarmConfig { float low, high; uint8_t enabled, sound, jump; };
struct GaugeConfig {
  uint32_t schema = 14;
  AlarmConfig alarms[kMetricCount] = {};
  uint16_t enabled_pages = (1 << kDataPages) - 1;
  uint16_t alarm_return_seconds = 5, page_return_seconds = 30;
  uint16_t bar_color = 0x147F;
  uint8_t style = 1, touch = 1, operation_sound = 1, alarm_sound = 1, volume = 2;
  uint8_t auto_brightness = 1, brightness = 180, brightness_min = 25, brightness_max = 255;
  uint8_t boot_last = 1, default_page = 0, last_page = 0, page_return = 0, alarm_return = 1;
  uint8_t trend_metric = 1, time_div = 2, record_interval = 0, smoothing = 1;
  uint8_t alarm_lines = 1, background_record = 1, palette_slot = 0;
  // Default physical installation: vehicle forward is sensor +Z, vehicle up is +X.
  uint8_t screen_flip = 0, imu_enabled = 1, imu_forward = 4, imu_up = 0;
  uint8_t imu_calibrated = 0, g_range = 1, imu_filter = 1, continuous_record = 1;
  uint8_t record_seconds = 1, event_enabled = 1, event_before = 5, event_after = 10;
  float event_g = 0.6f, gyro_bias[3] = {}, accel_bias[3] = {}, pitch_zero = 0, roll_zero = 0;
  uint8_t custom_cells = 3, custom_style = 0; // 0: horizontal, 1: ring
  uint8_t custom_metrics[4] = {4,3,0,9};
  // Force new fields to begin at the former V4 checksum (including its padding).
  alignas(4) uint8_t encoder_reverse=0,encoder_phases=4,encoder_acceleration=1;
  uint8_t custom_range_enabled[4]={};
  float custom_min[4]={},custom_max[4]={};
  // 0 follows the selected Bar color; any other RGB565 value is independent.
  uint16_t gear_color = 0xFFFF;
  // Start at the V6 checksum, not its trailing padding. Zero follows Bar.
  alignas(4) uint16_t pixel_color = 0xFFFF;
  // 0: wired TWAI, 1: ELM327-compatible BLE, 2: Wi-Fi ELM327 TCP.
  uint8_t data_source = 0;
  // 0 disables automatic muting; otherwise mute an active V1 alert below km/h.
  uint8_t v1_low_speed_mute_kph = 30;
  // Persistent lamp-test timings: rear fog, reverse and front fog.
  uint16_t lamp_on_ms[VehicleData::kLampTestModeCount] = {63,63,63};
  uint16_t lamp_return_ms[VehicleData::kLampTestModeCount] = {62,62,62};
  // Independent operation click duration; alarms keep their original cadence.
  alignas(4) uint8_t operation_sound_ms = 8;
  alignas(4) uint8_t trend_range_enabled=0,trend_line_width=1,trend_color_index=0;
  float trend_min=0,trend_max=0;
  uint32_t checksum = 0;
};

struct TrendSample { uint32_t at; float value; bool valid; };
struct AlarmState { bool active = false, acknowledged = false; uint32_t entered_at = 0; };

class GaugeModel {
 public:
  explicit GaugeModel(VehicleData& data) : data(data) {}
  void begin();
  bool save();
  void defaults();
  void tick(bool trend_visible);
  void clearHistory();
  LiveValue value(uint8_t metric) const;
  LiveValue trendValue(uint8_t metric) const;
  const MetricSpec& trendSpec(uint8_t metric) const {return metric<kMetricCount?kMetrics[metric]:kTrendExtraMetrics[metric-kMetricCount];}
  float trendMinimum() const {return config.trend_range_enabled?config.trend_min:trendSpec(config.trend_metric).minimum;}
  float trendMaximum() const {return config.trend_range_enabled?config.trend_max:trendSpec(config.trend_metric).maximum;}
  bool alarm(uint8_t metric) const { return metric < kMetricCount && alarms[metric].active; }
  int metricFor(const LiveValue* value) const;
  int takeover() const;
  void acknowledge();
  bool moving() const { return data.speed_kph.fresh(millis(), 5000) && data.speed_kph.value > 0; }
  bool stationary() const { return data.speed_kph.fresh(millis(), 5000) && data.speed_kph.value == 0; }
  uint32_t interval() const;
  uint32_t foregroundPages(uint8_t page) const;
  uint32_t foregroundMetrics(uint8_t page) const;
  float customMinimum(int cell) const {return config.custom_range_enabled[cell]?config.custom_min[cell]:kMetrics[config.custom_metrics[cell]].minimum;}
  float customMaximum(int cell) const {return config.custom_range_enabled[cell]?config.custom_max[cell]:kMetrics[config.custom_metrics[cell]].maximum;}
  uint32_t window() const { return uint32_t(kTimeDivSeconds[config.time_div]) * 8000; }
  bool pageEnabled(uint8_t page) const {
    return page==kSettingsPage || (page<kPageCount && (visible_pages_ & (uint32_t(1)<<page)));
  }
  bool setPageVisible(uint8_t page,bool visible);
  uint8_t visiblePageCount() const;
  uint8_t validPage(uint8_t page) const;
  const TrendSample& sample(size_t index) const { return samples_[(head_ + capacity() - count_ + index) % capacity()]; }
  size_t sampleCount() const { return count_; }
  size_t capacity() const { return sample_capacity_; }
  VehicleData& data;
  GaugeConfig config;
  uint8_t lamp_current_hz = 1;
  AlarmState alarms[kMetricCount];
  uint32_t sound_events = 0;
  bool request_palette = false, request_dtc = false;
  bool sound_test = false, sound_test_double = false;
  bool calibrate_imu = false, zero_level = false, calibrate_forward = false, clear_records = false;
  bool screen_preview = false;
  bool toggle_wifi=false;
  uint8_t saved_screen_flip = 0;
  String notice;
 private:
  uint32_t visible_pages_=(uint32_t(1)<<kPageCount)-1;
  uint32_t saved_visible_pages_=0;
  Preferences preferences_;
  TrendSample* samples_ = nullptr;
  size_t sample_capacity_ = 0;
  size_t head_ = 0, count_ = 0;
  uint32_t last_record_ = 0, last_source_ = 0;
  bool recording_ = false;
  GaugeConfig saved_;
  uint8_t saved_lamp_current_hz_ = 1;
};
