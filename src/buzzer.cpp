#include "buzzer.hpp"

namespace {
constexpr uint8_t kChannel = 6;
// A passive buzzer needs alternating voltage. At 8-bit PWM, duty 255 is
// almost constant high and can make the nominal loudest setting go silent.
uint8_t dutyForVolume(uint8_t volume) {
  return volume == 1 ? 96 : volume == 2 ? 112 : 128;
}
}

void Buzzer::begin() {
  ledcSetup(kChannel, 2600, 8);
  ledcAttachPin(pin_, kChannel);
  ledcWrite(kChannel, 0);
  const esp_timer_create_args_t timer={.callback=&Buzzer::stopPulse,.arg=this,.dispatch_method=ESP_TIMER_TASK,.name="gauge-beep"};
  esp_timer_create(&timer,&pulse_timer_);
}

void Buzzer::click() { if(operations_){update();if(!busy())start(3000,operation_ms_,1,0);} }
void Buzzer::alertOnce() { if(alarms_) start(2400,75,1,0); }
void Buzzer::alertDouble() { if(alarms_) start(2800,70,2,75); }

void Buzzer::start(uint16_t frequency, uint16_t duration_ms, uint8_t remaining,
                   uint16_t gap_ms) {
  if(!volume_)return;
  frequency_ = frequency;
  duration_ms_ = duration_ms;
  gap_ms_ = gap_ms;
  remaining_ = remaining;
  pulse();
}

void Buzzer::pulse(){
  if(pulse_timer_)esp_timer_stop(pulse_timer_);
  pulse_finished_=false;
  sounding_=true;
  ledcWriteTone(kChannel, frequency_);
  ledcWrite(kChannel, dutyForVolume(volume_));
  phase_deadline_ = millis() + duration_ms_;
  if(pulse_timer_)esp_timer_start_once(pulse_timer_,uint64_t(duration_ms_)*1000);
}

void Buzzer::stopPulse(void* context){
  auto* buzzer=static_cast<Buzzer*>(context);
  ledcWrite(kChannel,0);
  buzzer->pulse_finished_=true;
}

void Buzzer::update() {
  if (!remaining_)return;
  if (sounding_) {
    if(!pulse_finished_&&static_cast<int32_t>(millis()-phase_deadline_)<0)return;
    ledcWrite(kChannel, 0);
    sounding_ = false;
    pulse_finished_=false;
    --remaining_;
    if (remaining_)phase_deadline_ = millis() + gap_ms_;
  } else {
    if(static_cast<int32_t>(millis()-phase_deadline_)>=0)pulse();
  }
}

