#include "v1_protocol.hpp"

#include <algorithm>
#include <cstring>

namespace {
uint8_t checksum(const uint8_t* data,size_t length){uint8_t sum=0;for(size_t i=0;i<length;++i)sum+=data[i];return sum;}
uint8_t rawBars(uint8_t raw,VehicleData::V1Band band){
  if(!raw)return 0;
  const uint8_t* limits=nullptr;
  static const uint8_t x[]={0x95,0x9f,0xa9,0xb3,0xbc,0xc4,0xcf,0xff};
  static const uint8_t k[]={0x87,0x8f,0x99,0xa3,0xad,0xb7,0xc1,0xff};
  static const uint8_t ka[]={0x8f,0x96,0x9d,0xa4,0xab,0xb2,0xb9,0xff};
  limits=band==VehicleData::V1Band::kX?x:band==VehicleData::V1Band::kK?k:ka;
  for(uint8_t i=0;i<8;++i)if(raw<=limits[i])return i+1;
  return 8;
}
uint8_t displayBars(uint8_t image){
  uint8_t count=0;
  for(uint8_t bit=0;bit<8;++bit)count+=uint8_t((image>>bit)&1u);
  return count;
}
bool decodeBand(uint8_t code,VehicleData::V1Band& band,VehicleData::V1Direction& direction){
  switch(code){
    case 0x21:band=VehicleData::V1Band::kLaser;direction=VehicleData::V1Direction::kAhead;return true;
    case 0x81:band=VehicleData::V1Band::kLaser;direction=VehicleData::V1Direction::kBehind;return true;
    case 0x24:band=VehicleData::V1Band::kK;direction=VehicleData::V1Direction::kAhead;return true;
    case 0x44:band=VehicleData::V1Band::kK;direction=VehicleData::V1Direction::kBeside;return true;
    case 0x84:band=VehicleData::V1Band::kK;direction=VehicleData::V1Direction::kBehind;return true;
    case 0x22:band=VehicleData::V1Band::kKa;direction=VehicleData::V1Direction::kAhead;return true;
    case 0x42:band=VehicleData::V1Band::kKa;direction=VehicleData::V1Direction::kBeside;return true;
    case 0x82:band=VehicleData::V1Band::kKa;direction=VehicleData::V1Direction::kBehind;return true;
    case 0x28:band=VehicleData::V1Band::kX;direction=VehicleData::V1Direction::kAhead;return true;
    case 0x48:band=VehicleData::V1Band::kX;direction=VehicleData::V1Direction::kBeside;return true;
    case 0x88:band=VehicleData::V1Band::kX;direction=VehicleData::V1Direction::kBehind;return true;
    default:return false;
  }
}
char displayMode(uint8_t seven_segments,uint8_t aux0,uint8_t aux1){
  // ESP Specification 3.016, infDisplayData: Aux0 B4/B5 = Euro/custom,
  // Aux1 B2/B3 = operating mode. Older V1s can expose only the segment image.
  const bool euro=(aux0&0x10)!=0,custom=(aux0&0x20)!=0;
  switch((aux1>>2)&3){
    case 1:return euro?(custom?'C':'U'):'A';
    case 2:return euro?(custom?'c':'u'):'l';
    case 3:return euro?'-':'L';
  }
  switch(seven_segments&0x7f){
    case 0x77:return 'A'; // a b c e f g
    case 0x18:return 'l'; // d e
    case 0x38:return 'L'; // d e f
    case 0x39:return 'C'; // a d e f
    case 0x58:return 'c'; // d e g
    case 0x3e:return 'U'; // b c d e f
    case 0x1c:return 'u'; // c d e
    default:return '-';
  }
}
}

void V1ProtocolDecoder::reset(){buffered_=0;memset(received_,0,sizeof(received_));memset(alerts_,0,sizeof(alerts_));}

size_t V1ProtocolDecoder::startAlertPacket(uint8_t* out,size_t capacity){
  if(capacity<7)return 0;
  out[0]=0xaa;out[1]=0xda;out[2]=0xe4;out[3]=0x41;out[4]=0x01;out[5]=checksum(out,5);out[6]=0xab;
  return 7;
}

size_t V1ProtocolDecoder::mutePacket(bool mute,uint8_t* out,size_t capacity){
  if(capacity<7)return 0;
  out[0]=0xaa;out[1]=0xda;out[2]=0xe4;out[3]=mute?0x34:0x35;out[4]=0x01;out[5]=checksum(out,5);out[6]=0xab;
  return 7;
}

void V1ProtocolDecoder::feed(const uint8_t* bytes,size_t length,VehicleData::V1State& state,uint32_t now){
  if(!bytes||!length)return;
  if(length>sizeof(buffer_)-buffered_){buffered_=0;if(length>sizeof(buffer_)){bytes+=length-sizeof(buffer_);length=sizeof(buffer_);}}
  memcpy(buffer_+buffered_,bytes,length);buffered_+=length;
  while(buffered_){
    size_t start=0;while(start<buffered_&&buffer_[start]!=0xaa)++start;
    if(start){memmove(buffer_,buffer_+start,buffered_-start);buffered_-=start;}
    if(buffered_<6)return;
    // The official ESP frame length is header(5) + PL + terminator(1).
    // Some older third-party captures advertise PL one byte short; accept
    // their observed length only when the official end position is not 0xAB.
    const size_t official_length=size_t(buffer_[4])+6;
    const size_t legacy_length=official_length+1;
    if(official_length<7||legacy_length>sizeof(buffer_)){memmove(buffer_,buffer_+1,--buffered_);continue;}
    if(buffered_<official_length)return;
    size_t packet_length=0;
    if(buffer_[official_length-1]==0xab)packet_length=official_length;
    else if(buffered_<legacy_length)return;
    else if(buffer_[legacy_length-1]==0xab)packet_length=legacy_length;
    if(!packet_length){memmove(buffer_,buffer_+1,--buffered_);continue;}
    // Actual V1 GATT notifications may combine frames; consume exactly one.
    process(buffer_,packet_length,state,now);
    memmove(buffer_,buffer_+packet_length,buffered_-packet_length);buffered_-=packet_length;
  }
}

void V1ProtocolDecoder::process(const uint8_t* packet,size_t length,VehicleData::V1State& state,uint32_t now){
  ++state.packets;state.last_packet_at=now;
  if(packet[3]==0x31&&length>=14){
    const uint8_t* p=packet+5;
    ++state.display_packets;state.last_display_at=now;
    state.display_strength=displayBars(p[2]);
    // ESP infDisplayData images: bits 5/6/7 are front/side/rear arrows.
    // Retain both images so the UI can alternate their arrow bits.
    state.display_image1=p[3];
    state.display_image2=p[4];
    if(state.alert)state.strength=state.display_strength;
    if(p[5]&0x04){
      const char mode=displayMode(p[0],p[5],p[6]);
      if(mode!='-'){state.mode=mode;state.mode_valid=true;}
    }
    return;
  }
  if(length<14||packet[3]!=0x43)return;
  const uint8_t* p=packet+5;
  const uint8_t count=p[0]&0x0f,index=(p[0]>>4)&0x0f;
  if(count==0){state.alert=false;state.muted=false;state.band=VehicleData::V1Band::kNone;state.direction=VehicleData::V1Direction::kNone;state.bogey_count=state.strength=state.display_strength=0;state.display_image1=state.display_image2=0;memset(received_,0,sizeof(received_));return;}
  if(count>15||index==0||index>15)return;
  Alert alert;
  if(!decodeBand(p[5],alert.band,alert.direction))return;
  alert.frequency_ghz=float((uint16_t(p[1])<<8)|p[2])/1000.0f;
  const uint8_t front=rawBars(p[3],alert.band),rear=rawBars(p[4],alert.band);
  const uint8_t bars=std::max(front,rear);
  alert.strength=bars;
  alert.priority=(p[6]&0x80)!=0;
  alerts_[index-1]=alert;received_[index-1]=true;
  bool complete=true;for(uint8_t i=0;i<count;++i)complete&=received_[i];if(!complete)return;
  uint8_t selected=0;for(uint8_t i=1;i<count;++i){if((alerts_[i].priority&&!alerts_[selected].priority)||
      (alerts_[i].priority==alerts_[selected].priority&&alerts_[i].strength>alerts_[selected].strength))selected=i;}
  const Alert& best=alerts_[selected];state.alert=true;state.band=best.band;state.direction=best.direction;
  state.frequency_ghz=best.frequency_ghz;
  state.strength=(now-state.last_display_at<=1000)?state.display_strength:best.strength;
  state.bogey_count=count;
  memset(received_,0,sizeof(received_));
}
