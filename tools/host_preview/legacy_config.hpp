#pragma once
struct LegacyGaugeConfig {
  uint32_t schema = 3;
  AlarmConfig alarms[kMetricCount] = {};
  uint16_t enabled_pages = (1 << 15) - 1;
  uint16_t alarm_return_seconds = 5, page_return_seconds = 30;
  uint16_t bar_color = 0x147F;
  uint8_t style = 1, touch = 1, operation_sound = 1, alarm_sound = 1, volume = 2;
  uint8_t auto_brightness = 1, brightness = 180, brightness_min = 25, brightness_max = 255;
  uint8_t boot_last = 1, default_page = 0, last_page = 0, page_return = 0, alarm_return = 1;
  uint8_t trend_metric = 1, time_div = 2, record_interval = 0, smoothing = 1;
  uint8_t alarm_lines = 1, background_record = 1, palette_slot = 0;
  uint8_t screen_flip = 0, imu_enabled = 1, imu_forward = 0, imu_up = 4;
  uint8_t imu_calibrated = 0, g_range = 1, imu_filter = 1, continuous_record = 1;
  uint8_t record_seconds = 1, event_enabled = 1, event_before = 5, event_after = 10;
  float event_g = 0.6f, gyro_bias[3] = {}, accel_bias[3] = {}, pitch_zero = 0, roll_zero = 0;
  uint32_t checksum = 0;
};
