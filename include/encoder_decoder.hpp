#pragma once
#include <stdint.h>

// Only finish at a detent state. Adjacent contact bounce cancels naturally.
struct EncoderDecoder {
  uint8_t state=3, phases=4;
  int8_t partial=0;
  uint32_t a_edges=0,b_edges=0,invalid=0,positive=0,negative=0;
  inline __attribute__((always_inline)) int8_t feed(uint8_t next) {
    const uint8_t old=state,changed=state^next;
    if(changed&2)++a_edges;if(changed&1)++b_edges;
    state=next;
    if(changed==3){++invalid;partial=0;return 0;}
    if(!changed)return 0;
    const int8_t d=((old>>1)^(next&1))?-1:1;
    partial+=d;
    if(next==3||(phases==2&&next==0)){
      int8_t step=partial>=phases?1:partial<=-int(phases)?-1:0;
      partial=0;if(step>0)++positive;if(step<0)++negative;return step;
    }
    return 0;
  }
};
