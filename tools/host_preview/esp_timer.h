#pragma once
#include <Arduino.h>

enum esp_timer_dispatch_t {ESP_TIMER_TASK};
struct esp_timer_create_args_t {
  void (*callback)(void*);
  void* arg;
  esp_timer_dispatch_t dispatch_method;
  const char* name;
  bool skip_unhandled_events=false;
};
struct PreviewTimer {
  esp_timer_create_args_t args;
  uint64_t deadline_us=0;
  bool active=false;
};
using esp_timer_handle_t=PreviewTimer*;
inline esp_timer_handle_t preview_pulse_timer=nullptr;
inline int esp_timer_create(const esp_timer_create_args_t* args,esp_timer_handle_t* handle){
  *handle=new PreviewTimer{*args};preview_pulse_timer=*handle;return 0;
}
inline int esp_timer_stop(esp_timer_handle_t timer){timer->active=false;return 0;}
inline int esp_timer_start_once(esp_timer_handle_t timer,uint64_t delay_us){
  timer->deadline_us=uint64_t(preview_now)*1000+delay_us;timer->active=true;return 0;
}
inline void previewFireTimers(){
  if(preview_pulse_timer&&preview_pulse_timer->active&&
     uint64_t(preview_now)*1000>=preview_pulse_timer->deadline_us){
    preview_pulse_timer->active=false;
    preview_pulse_timer->args.callback(preview_pulse_timer->args.arg);
  }
}
