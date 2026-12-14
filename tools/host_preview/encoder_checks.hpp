#pragma once
#include "encoder_decoder.hpp"
inline void checkEncoder(){
  for(int phases:{2,4}){
    EncoderDecoder d;d.phases=phases;int steps=0;
    for(int j=0;j<10;++j)for(int s:{1,0,2,3})steps+=d.feed(s);
    assert(steps==40/phases&&d.a_edges==20&&d.b_edges==20&&d.invalid==0);
    for(int j=0;j<10;++j)for(int s:{2,0,1,3})steps+=d.feed(s);
    assert(steps==0);
    d=EncoderDecoder{};d.phases=phases;steps=0;
    for(int s:{1,3,1,0,1,0,2,0,2,3,2,3})steps+=d.feed(s);
    assert(steps==4/phases);
    d=EncoderDecoder{};d.phases=phases;
    for(int j=0;j<20;++j){assert(d.feed(1)==0);assert(d.feed(3)==0);}
    assert(d.positive==0&&d.negative==0&&d.b_edges==0);
    assert(d.feed(0)==0&&d.invalid==1);d.feed(3);assert(d.invalid==2);
  }
  printf("Encoder: both directions, 2/4 phase, contact bounce, stuck input and invalid transitions passed\n");
}
