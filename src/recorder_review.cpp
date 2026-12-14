#include "drive_recorder.hpp"
#include <algorithm>
#include <cmath>
namespace {
uint16_t crc(const void* ptr,size_t n){uint16_t c=0xFFFF;const uint8_t* b=(const uint8_t*)ptr;while(n--){c^=uint16_t(*b++)<<8;for(int j=0;j<8;++j)c=c&0x8000?(c<<1)^0x1021:c<<1;}return c;}
}
void DriveRecorder::reviewEvent(uint8_t slot){
  review_notice_="";review_context_={};review_ready_=review_loading_=false;review_offset_=0;review_slot_=slot;
  if(model_.data.fram_online&&readEvent(slot,review_header_)){
    EventContext c;
    if(read(event_context::kBase+slot*event_context::kStride,&c,sizeof(c))&&event_context::matches(c,review_header_.generation,review_header_.session,review_header_.at))review_context_=c;
    review_loading_=true;
  }
}
void DriveRecorder::reviewTrip(uint32_t session){review_notice_="";trip_find_=false;historical_trip_=TripSummary{};historical_trip_.session=session;trip_scan_=0;trip_scan_head_=index_.head;trip_scan_count_=index_.count;trip_scanning_=model_.data.fram_online;}
void DriveRecorder::adjacentTrip(int direction){review_notice_="";trip_find_=true;trip_direction_=direction;trip_candidate_=0;trip_scan_=0;trip_scan_head_=index_.head;trip_scan_count_=index_.count;trip_scanning_=model_.data.fram_online;}
void DriveRecorder::updateReview(){
  if(review_loading_){
    const uint32_t total=review_header_.count*sizeof(MotionRecord),n=std::min(uint32_t(120),total-review_offset_);
    if(!read(81920+review_slot_*16384+sizeof(EventHeader)+review_offset_,((uint8_t*)review_)+review_offset_,n)){review_loading_=false;return;}
    review_offset_+=n;
    if(review_offset_==total){review_loading_=false;review_ready_=crc(review_,total)==review_header_.data_crc;if(!review_ready_)model_.notice="事件校验失败，不显示损坏数据";}
    return;
  }
  if(trip_scanning_){
    for(int i=0;i<8&&trip_scan_<trip_scan_count_;++i,++trip_scan_){
      DriveRecord r;PedalRecord pedal{};const uint32_t slot=(trip_scan_head_+1152-1-trip_scan_)%1152;
      if(!read(4096+slot*sizeof(r),&r,sizeof(r)))continue;
      if(r.flags&drive_record::kPedalExtension){if(!read(drive_record::pedalAddress(slot),&pedal,sizeof(pedal)))continue;}
      if(r.crc!=drive_record::checksum(r,(r.flags&drive_record::kPedalExtension)?&pedal:nullptr))continue;
      if(trip_find_){const uint32_t current=historical_trip_.session;
        if(trip_direction_>0&&r.session<current&&r.session>trip_candidate_)trip_candidate_=r.session;
        if(trip_direction_<0&&r.session>current&&(!trip_candidate_||r.session<trip_candidate_))trip_candidate_=r.session;
        continue;
      }
      if(r.session!=historical_trip_.session)continue;
      auto& t=historical_trip_;t.seconds=std::max(t.seconds,r.at/1000);t.valid_flags|=r.flags;
      const float values[]={r.speed/10.f,float(r.rpm),r.coolant/10.f,r.oil/10.f,r.boost/1000.f,r.voltage/1000.f};
      float* dest[]={&t.max_speed,&t.max_rpm,&t.max_coolant,&t.max_oil,&t.max_boost,&t.min_voltage};
      for(int j=0;j<6;++j)if(r.flags&(1<<j))*dest[j]=j==5?std::min(*dest[j],values[j]):std::max(*dest[j],values[j]);
      if(r.flags&64)t.peak_g=std::max(t.peak_g,hypotf(r.gx/1000.f,r.gy/1000.f));
      if(r.flags&drive_record::kPedal1Valid){t.valid_flags|=drive_record::kPedal1Valid;t.max_pedal=std::max(t.max_pedal,drive_record::pedalTravelPct(pedal.pedal1_raw));}
      if(r.flags&drive_record::kBrakeValid){t.valid_flags|=drive_record::kBrakeValid;t.max_brake=std::max(t.max_brake,drive_record::brakeBar(pedal.brake_half_bar_offset));}
      if((r.flags&drive_record::kBrakeSwitchValid)&&(r.flags&drive_record::kBrakeLightOn))t.brake_light_seen=true;
    }
    if(trip_scan_>=trip_scan_count_){trip_scanning_=false;if(trip_find_){trip_find_=false;if(trip_candidate_)reviewTrip(trip_candidate_);else review_notice_=trip_direction_>0?"已是最早保留的行程":"已是最新保留的行程";}}
  }
}
