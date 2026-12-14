#pragma once
#include "vehicle_data.hpp"
#include <cstddef>

// Separate records in reserved FRAM space; old event headers/curves stay readable.
struct __attribute__((packed)) EventContext {
  uint32_t magic=0,generation=0,session=0,at=0,seconds=0;
  uint8_t flags=0,reserved[3]={};
  uint16_t crc=0;
};
namespace event_context {
constexpr uint32_t kMagic=0x31585443,kBase=1024,kStride=64;
static_assert(sizeof(EventContext)<=kStride,"Context fits reserved slot");
inline uint16_t checksum(const EventContext& c){
  const auto* p=reinterpret_cast<const uint8_t*>(&c);uint16_t crc=0xFFFF;
  for(size_t i=0;i<offsetof(EventContext,crc);++i){crc^=uint16_t(p[i])<<8;for(int n=0;n<8;++n)crc=crc&0x8000?(crc<<1)^0x1021:crc<<1;}return crc;
}
inline EventContext capture(const VehicleData& d,uint32_t now,uint32_t generation,uint32_t session){
  EventContext c;c.magic=kMagic;c.generation=generation;c.session=session;c.at=now;
  if(d.clock_sync_at&&now-d.clock_sync_at<=120000&&d.hour<24&&d.minute<60&&d.second<60){
    c.flags|=1;c.seconds=(d.hour*3600UL+d.minute*60UL+d.second+(now-d.clock_sync_at)/1000)%86400;
  }
  c.crc=checksum(c);return c;
}
inline bool matches(const EventContext& c,uint32_t generation,uint32_t session,uint32_t at){
  return c.magic==kMagic&&c.generation==generation&&c.session==session&&c.at==at&&c.crc==checksum(c)&&c.seconds<86400&&!(c.flags&~1);
}
}
