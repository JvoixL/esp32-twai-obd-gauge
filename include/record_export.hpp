#pragma once
#include "drive_recorder.hpp"
#include <cstring>
#include <cmath>
#include <algorithm>

namespace record_export {
constexpr uint32_t kBytes=131072,kRecords=4096,kTrend=40960,kEvents=81920;
struct __attribute__((packed)) Trend {uint32_t session,at;float value;uint8_t metric,valid;uint16_t crc;};
static_assert(sizeof(Trend)==16,"FRAM trend layout");
inline uint16_t crc(const void* ptr,size_t n,uint16_t c=0xffff){const auto* b=(const uint8_t*)ptr;while(n--){c^=uint16_t(*b++)<<8;for(int i=0;i<8;++i)c=c&0x8000?(c<<1)^0x1021:c<<1;}return c;}
// Metadata is captured before the copy. Slots overwritten while copying are
// excluded by sequence/cutoff and CRC rather than exported as mixed records.
struct Snapshot {
  uint8_t bytes[kBytes];
  uint16_t records[1152],trends[2560];
  uint16_t record_count=0,trend_count=0;
  bool events[3]={};
  DriveRecorder::ExportIndex index{};
  uint32_t captured_at=0,id=0;
  uint16_t scan=0,event_crc=0xffff;
  uint8_t phase=0,event_slot=0;
  template<class T>T get(uint32_t address) const {T v;memcpy(&v,bytes+address,sizeof(v));return v;}
  DriveRecord record(int n) const {return get<DriveRecord>(kRecords+records[n]*32);}
  PedalRecord pedal(int n) const {return get<PedalRecord>(drive_record::pedalAddress(records[n]));}
  Trend trend(int n) const {return get<Trend>(kTrend+trends[n]*16);}
  EventHeader event(int slot) const {return get<EventHeader>(kEvents+slot*16384);}
  MotionRecord point(int slot,int n) const {return get<MotionRecord>(kEvents+slot*16384+sizeof(EventHeader)+n*16);}
  EventContext context(int slot) const {auto c=get<EventContext>(event_context::kBase+slot*event_context::kStride);auto h=event(slot);return event_context::matches(c,h.generation,h.session,h.at)?c:EventContext{};}
  void begin(DriveRecorder::ExportIndex v,uint32_t now,uint32_t key){index=v;captured_at=now;id=key;record_count=trend_count=scan=0;phase=event_slot=0;event_crc=0xffff;memset(events,0,sizeof(events));}
  bool validateStep(){
    if(phase==0){for(int n=0;n<16&&scan<index.count;++n,++scan){uint32_t slot=(index.head+1152-index.count+scan)%1152;auto r=get<DriveRecord>(kRecords+slot*32);PedalRecord pedal{};const PedalRecord* extension=nullptr;if(r.flags&drive_record::kPedalExtension){pedal=get<PedalRecord>(drive_record::pedalAddress(slot));extension=&pedal;}
      if(r.sequence==index.next_sequence-index.count+scan&&r.crc==drive_record::checksum(r,extension))records[record_count++]=slot;
    }if(scan==index.count){phase=1;scan=0;}return false;}
    if(phase==1){for(int n=0;n<32&&scan<index.trend_count;++n,++scan){uint32_t slot=(index.trend_head+2560-index.trend_count+scan)%2560;auto t=get<Trend>(kTrend+slot*16);
      if(t.session<=index.session&&!(t.session==index.session&&t.at>captured_at)&&t.metric<kTrendMetricCount&&t.valid<=1&&std::isfinite(t.value)&&t.crc==crc(&t,14))trends[trend_count++]=slot;
    }if(scan==index.trend_count){phase=2;scan=0;}return false;}
    if(event_slot>=3)return true;
    auto h=event(event_slot);
    if(h.magic!=0x33545645||h.count==0||h.count>751||h.generation>index.event_generation||h.session>index.session||h.crc!=crc(&h,offsetof(EventHeader,crc))){++event_slot;scan=0;event_crc=0xffff;return false;}
    const uint16_t total=h.count*16,n=std::min(512,int(total-scan));
    event_crc=crc(bytes+kEvents+event_slot*16384+sizeof(EventHeader)+scan,n,event_crc);scan+=n;
    if(scan==total){events[event_slot]=event_crc==h.data_crc;++event_slot;scan=0;event_crc=0xffff;}
    return false;
  }
};
inline void number(char* b,size_t size,bool valid,float v,int decimals){if(valid&&std::isfinite(v))snprintf(b,size,"%.*f",decimals,double(v));else snprintf(b,size,"null");}
inline bool unsignedArg(const char* query,const char* key,uint32_t& v){
  const size_t n=strlen(key);bool found=false;v=0;
  while(query&&*query){const char* end=strchr(query,'&');if(!end)end=query+strlen(query);
    if(size_t(end-query)>n&&memcmp(query,key,n)==0&&query[n]=='='){if(found||end==query+n+1)return false;uint32_t value=0;
      for(const char* p=query+n+1;p<end;++p){if(*p<'0'||*p>'9'||value>(UINT32_MAX-uint32_t(*p-'0'))/10)return false;value=value*10+(*p-'0');}v=value;found=true;
    }query=*end?end+1:nullptr;
  }return found;
}
}
