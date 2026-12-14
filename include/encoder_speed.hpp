#pragma once
#include <stdint.h>
struct EncoderSpeed {
  uint32_t last=0;int8_t direction=0;uint8_t streak=0,gain=1;
  inline __attribute__((always_inline)) void feed(int8_t d,uint32_t now){
    const uint32_t dt=now-last;
    if(d!=direction||!last||dt>150000)streak=0;
    else if(streak<3)++streak;
    gain=streak>=2?(dt<60000?5:dt<120000?2:1):1;
    direction=d;last=now;
  }
};
