#pragma once
#include "gauge_model.hpp"
#include "ism330dhcx_reg.h"
class DriveRecorder;

class MotionSensor {
 public:
  explicit MotionSensor(GaugeModel& model) : model_(model) {}
  bool begin();
  void setSuspended(bool suspended){suspended_=suspended;}
  void setRecorder(DriveRecorder* recorder){recorder_=recorder;}
  void update(bool buzzer_busy);
  uint16_t calibrationProgress() const { return calibration_count_; }
 private:
  void sample(const float* acceleration, const float* gyro, bool contaminated);
  void map(const float* in, float* out) const;
  GaugeModel& model_;
  stmdev_ctx_t context_ = {};
  float gyro_[3] = {}, q_[4] = {1,0,0,0};
  float cal_acc_[3] = {}, cal_gyro_[3] = {}, cal_square_[3] = {};
  uint16_t calibration_count_ = 0;
  bool calibrating_ = false, initialized_ = false, enabled_ = true, suspended_ = false;
  uint32_t last_poll_ = 0, quiet_after_ = 0, last_temperature_ = 0, rate_at_ = 0, rate_samples_ = 0;
  uint32_t forward_started_ = 0;
  float forward_x_ = 0, forward_y_ = 0;
  uint16_t forward_count_ = 0;
  uint8_t orientation_=255;
  bool forward_flip_pending_=false;
  DriveRecorder* recorder_=nullptr;
};
