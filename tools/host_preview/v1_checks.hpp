#pragma once
#include <array>
#include <utility>
#include "v1_protocol.hpp"

void checkV1Protocol(){
  auto make=[](uint8_t table,uint16_t mhz,uint8_t front,uint8_t rear,uint8_t band,uint8_t aux,uint8_t check=0){
    return std::array<uint8_t,14>{0xaa,0xd6,0xea,0x43,0x07,table,uint8_t(mhz>>8),uint8_t(mhz),front,rear,band,aux,check,0xab};
  };
  VehicleData::V1State state;V1ProtocolDecoder decoder;
  auto display=[](uint8_t aux0,uint8_t aux1,uint8_t segments,uint8_t bars,uint8_t image1=0,uint8_t image2=0){
    std::array<uint8_t,15> packet={0xaa,0xd6,0xea,0x31,0x09,segments,segments,bars,image1,image2,aux0,aux1,0,0,0xab};
    uint8_t sum=0;for(int i=0;i<13;++i)sum+=packet[i];packet[13]=sum;return packet;
  };
  for(const auto& item:std::array<std::pair<uint8_t,char>,7>{{{0x04,'A'},{0x08,'l'},{0x0c,'L'},
      {0x14,'U'},{0x18,'u'},{0x34,'C'},{0x38,'c'}}}){
    const auto packet=display(0x04|(item.first&0x30),item.first&0x0c,0,0xff);
    decoder.feed(packet.data(),packet.size(),state,40);
    assert(state.mode_valid&&state.mode==item.second);
  }
  assert(state.display_packets==7&&state.display_strength==8);
  auto blinking_arrow=display(0x04,0x04,0,0x0f,0x20,0x00);
  decoder.feed(blinking_arrow.data(),blinking_arrow.size(),state,50);
  assert(state.display_image1==0x20&&state.display_image2==0);
  // Exact three-alert capture included in the upstream V1 project.
  auto first=make(0x13,0x291d,0x21,0x85,0x88,0x00,0xe8);decoder.feed(first.data(),first.size(),state,100);assert(!state.alert);
  auto second=make(0x23,0x5e56,0x92,0x83,0x24,0x00,0x00);decoder.feed(second.data(),second.size(),state,110);assert(!state.alert);
  auto third=make(0x33,0x878c,0xb6,0x81,0x22,0x80,0x30);decoder.feed(third.data(),third.size(),state,120);
  assert(state.alert&&state.bogey_count==3&&state.band==VehicleData::V1Band::kKa);
  // A recent infDisplayData packet is authoritative for the displayed bar
  // count; the alert table still supplies band, direction and frequency.
  assert(state.direction==VehicleData::V1Direction::kAhead&&state.frequency_ghz>34.699f&&state.strength==4);
  auto four_bars=display(0x34,0x08,0,0x0f);decoder.feed(four_bars.data(),four_bars.size(),state,125);
  assert(state.display_strength==4&&state.strength==4);
  auto clear=make(0x00,0,0,0,0,0);decoder.feed(clear.data(),clear.size(),state,130);assert(!state.alert&&state.bogey_count==0);
  assert(state.mode=='c');
  auto single=make(0x11,0x878c,0xb6,0x81,0x22,0x80,0x30);
  decoder.feed(single.data(),5,state,140);assert(!state.alert);
  decoder.feed(single.data()+5,single.size()-5,state,141);
  assert(state.alert&&state.band==VehicleData::V1Band::kKa);
  uint8_t request[8]={};assert(V1ProtocolDecoder::startAlertPacket(request,sizeof(request))==7);
  assert(request[0]==0xaa&&request[1]==0xda&&request[2]==0xe4&&request[3]==0x41&&request[6]==0xab);
  assert(V1ProtocolDecoder::mutePacket(true,request,sizeof(request))==7&&request[3]==0x34&&request[5]==0x9d);
  assert(V1ProtocolDecoder::mutePacket(false,request,sizeof(request))==7&&request[3]==0x35&&request[5]==0x9e);
  printf("V1 official and legacy framing / real mode / alert table / priority / clear passed\n");
}
