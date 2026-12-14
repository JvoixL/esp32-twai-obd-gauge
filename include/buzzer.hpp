#pragma once

#include <Arduino.h>
#include <esp_timer.h>

class Buzzer {
 public:
  explicit Buzzer(int pin) : pin_(pin) {}

  void begin();
  void click();
  void alertOnce();
  void alertDouble();
  void update();
  bool busy() const { return remaining_ != 0; }
  void configure(uint8_t volume,bool operations,bool alarms,uint8_t operation_ms){
    volume_=volume;operations_=operations;alarms_=alarms;operation_ms_=operation_ms;
  }

 private:
  void start(uint16_t frequency, uint16_t duration_ms, uint8_t remaining,
             uint16_t gap_ms);
  void pulse();
  static void stopPulse(void* context);

  uint8_t volume_=2;
  uint8_t operation_ms_=8;
  bool operations_=true,alarms_=true;
  int pin_;
  uint32_t phase_deadline_ = 0;
  uint16_t frequency_ = 2600;
  uint16_t duration_ms_ = 8;
  uint16_t gap_ms_ = 70;
  uint8_t remaining_ = 0;
  bool sounding_ = false;
  volatile bool pulse_finished_ = false;
  esp_timer_handle_t pulse_timer_ = nullptr;
};

