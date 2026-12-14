#include "drive_recorder.hpp"
#include <Wire.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {
constexpr uint32_t kMagic=0x33474147,kSummaryStart=4096,kSummaryCount=1152;
constexpr uint32_t kTrendStart=40960,kTrendBytes=40960,kEventsStart=81920,kEventSlotBytes=16384;
static_assert(sizeof(DriveRecord)==32,"Disk format");static_assert(sizeof(PedalRecord)==3,"Pedal extension format");static_assert(sizeof(MotionRecord)==16,"Event format");
uint16_t crc16(const void* ptr,size_t count,uint16_t crc=0xFFFF){const uint8_t* data=(const uint8_t*)ptr;for(size_t i=0;i<count;++i){crc^=uint16_t(data[i])<<8;for(int b=0;b<8;++b)crc=crc&0x8000?(crc<<1)^0x1021:crc<<1;}return crc;}
int16_t quantize(float v,float scale){return std::max(-32767.0f,std::min(32767.0f,roundf(v*scale)));}
}

bool DriveRecorder::read(uint32_t address,void* output,size_t length){
  if(address+length>131072)return false;auto* data=(uint8_t*)output;
  while(length){const size_t chunk=std::min({length,size_t(64),size_t(65536-(address&65535))});const uint8_t chip=0x50|((address>>16)&1);
    Wire.beginTransmission(chip);Wire.write(uint8_t(address>>8));Wire.write(uint8_t(address));
    if(Wire.endTransmission(false)!=0 || Wire.requestFrom(chip,uint8_t(chunk),uint8_t(true))!=chunk){++model_.data.fram_errors;return false;}
    for(size_t i=0;i<chunk;++i)data[i]=Wire.read();data+=chunk;address+=chunk;length-=chunk;
  }return true;
}
bool DriveRecorder::readExportBytes(uint32_t address,void* output,size_t length){return length<=256&&model_.data.fram_online&&read(address,output,length);}
bool DriveRecorder::write(uint32_t address,const void* source,size_t length){
  if(address+length>131072)return false;const auto* data=(const uint8_t*)source;
  while(length){const size_t chunk=std::min({length,size_t(30),size_t(65536-(address&65535))});const uint8_t chip=0x50|((address>>16)&1);
    Wire.beginTransmission(chip);Wire.write(uint8_t(address>>8));Wire.write(uint8_t(address));Wire.write(data,chunk);
    if(Wire.endTransmission()!=0){++model_.data.fram_errors;return false;}data+=chunk;address+=chunk;length-=chunk;
  }return true;
}
bool DriveRecorder::commit(){++index_.generation;index_.crc=crc16(&index_,offsetof(Index,crc));return write((index_.generation&1)?256:0,&index_,sizeof(index_));}
bool DriveRecorder::begin(){
  for(uint8_t addr:{uint8_t(0x50),uint8_t(0x51)}){Wire.beginTransmission(addr);if(Wire.endTransmission()!=0)return false;}
  Index a={},b={};bool va=read(0,&a,sizeof(a))&&a.magic==kMagic&&a.crc==crc16(&a,offsetof(Index,crc));
  bool vb=read(256,&b,sizeof(b))&&b.magic==kMagic&&b.crc==crc16(&b,offsetof(Index,crc));
  if(va||vb)index_=!vb||(va&&int32_t(a.generation-b.generation)>0)?a:b;
  if(!(va||vb)||index_.head>=kSummaryCount||index_.count>kSummaryCount||index_.trend_head>=kTrendBytes/16||index_.trend_count>kTrendBytes/16)index_={kMagic,0,0,0,0,1,0,0,0,0};
  ++index_.session;trip_.session=index_.session;
  model_.data.fram_online=commit();model_.data.record_count=index_.count;
  for(uint8_t slot=0;slot<3;++slot){EventHeader h;if(readEvent(slot,h))++event_count_;}
  return model_.data.fram_online;
}
DriveRecord DriveRecorder::snapshot(PedalRecord& pedal){
  auto& d=model_.data;DriveRecord r={};r.sequence=index_.next_sequence;r.session=index_.session;r.at=millis();
  const LiveValue values[]={d.speed_kph,d.rpm,d.coolant_c,d.oil_c,d.boost_bar_gauge,d.battery_v};
  const uint32_t fresh_ms[]={5000,5000,45000,45000,8000,15000};
  for(int i=0;i<6;++i)if(values[i].fresh(r.at,fresh_ms[i]))r.flags|=1<<i;
  r.speed=std::max(0,int(quantize(d.speed_kph.value,10)));r.rpm=std::max(0,int(quantize(d.rpm.value,1)));
  r.coolant=quantize(d.coolant_c.value,10);r.oil=quantize(d.oil_c.value,10);r.boost=quantize(d.boost_bar_gauge.value,1000);r.voltage=std::max(0,int(quantize(d.battery_v.value,1000)));
  if(d.imu_valid&&!d.imu_interference&&r.at-d.imu_updated_at<250){r.flags|=64;r.gx=quantize(d.longitudinal_g,1000);r.gy=quantize(d.lateral_g,1000);}
  if(d.imu_interference)r.flags|=128;
  r.flags|=drive_record::kPedalExtension;
  if(d.pedal_position_pct.fresh(r.at,15000)){r.flags|=drive_record::kPedal1Valid;pedal.pedal1_raw=constrain(int(lroundf(d.pedal_position_pct.value*255.0f/100.0f)),0,255);}
  if(d.pedal_position2_pct.fresh(r.at,20000)){r.flags|=drive_record::kPedal2Valid;pedal.pedal2_raw=constrain(int(lroundf(d.pedal_position2_pct.value*255.0f/100.0f)),0,255);}
  if(d.brake_pressure_bar.fresh(r.at,15000)){r.flags|=drive_record::kBrakeValid;pedal.brake_half_bar_offset=constrain(int(lroundf((d.brake_pressure_bar.value+8.0f)*2.0f)),0,255);}
  if(d.brake_light_updated_at&&r.at-d.brake_light_updated_at<=15000){r.flags|=drive_record::kBrakeSwitchValid;if(d.brake_light_on)r.flags|=drive_record::kBrakeLightOn;}
  r.crc=drive_record::checksum(r,&pedal);return r;
}
MotionRecord DriveRecorder::motion(){auto& d=model_.data;MotionRecord r={};r.at=millis();r.gx=quantize(d.longitudinal_g,1000);r.gy=quantize(d.lateral_g,1000);r.gz=quantize(d.vertical_g,1000);r.pitch=quantize(d.pitch,100);r.roll=quantize(d.roll,100);r.flags=(d.imu_valid&&r.at-d.imu_updated_at<250&&!d.imu_interference)?1:0;if(d.imu_interference)r.flags|=2;return r;}
void DriveRecorder::updateTrip(){
  auto& d=model_.data;trip_.seconds=millis()/1000;
  const LiveValue values[]={d.speed_kph,d.rpm,d.coolant_c,d.oil_c,d.boost_bar_gauge,d.battery_v};
  const uint32_t fresh_ms[]={5000,5000,45000,45000,8000,15000};
  float* dest[]={&trip_.max_speed,&trip_.max_rpm,&trip_.max_coolant,&trip_.max_oil,&trip_.max_boost,&trip_.min_voltage};
  for(int i=0;i<6;++i)if(values[i].fresh(millis(),fresh_ms[i])){trip_.valid_flags|=1<<i;*dest[i]=i==5?std::min(*dest[i],values[i].value):std::max(*dest[i],values[i].value);}
  if(d.imu_valid){trip_.valid_flags|=64;trip_.peak_g=std::max(trip_.peak_g,hypotf(d.longitudinal_g,d.lateral_g));}
  const uint32_t now=millis();
  if(d.pedal_travel_pct.fresh(now,15000)){trip_.valid_flags|=drive_record::kPedal1Valid;trip_.max_pedal=std::max(trip_.max_pedal,d.pedal_travel_pct.value);}
  if(d.brake_pressure_bar.fresh(now,15000)){trip_.valid_flags|=drive_record::kBrakeValid;trip_.max_brake=std::max(trip_.max_brake,d.brake_pressure_bar.value);}
  if(d.brake_light_updated_at&&now-d.brake_light_updated_at<=15000&&d.brake_light_on)trip_.brake_light_seen=true;
}
void DriveRecorder::trigger(uint16_t reason){
  if(writes_paused_||capturing_||writing_||!model_.data.fram_online)return;
  reason_=reason;triggered_at_=millis();event_count_points_=0;
  event_context_=event_context::capture(model_.data,triggered_at_,index_.event_generation+1,index_.session);
  uint16_t take=std::min<uint16_t>(pre_count_,model_.config.event_before*50);
  for(uint16_t i=0;i<take;++i)event_[event_count_points_++]=pre_[(pre_head_+251-take+i)%251];
  capturing_=true;
}
void DriveRecorder::update(){
  const uint32_t now=millis();
  if(writes_paused_){if(model_.clear_records){model_.clear_records=false;model_.notice="请先关闭 Wi-Fi 热点";}return;}
  updateTrip();if(!model_.data.fram_online)return;
  auto& c=model_.config;
  updateReview();
  if(model_.clear_records){model_.clear_records=false;if(!model_.moving())model_.notice=clear()?"驾驶记录已清空":"清空失败：存储器通信错误";}
  uint32_t active=0;for(uint8_t i=0;i<kMetricCount;++i)if(model_.alarm(i))active|=1u<<i;
  const uint32_t entered=active&~previous_alarms_;previous_alarms_=active;
  if(entered&&c.event_enabled){uint16_t reason=1;while(reason<=kMetricCount&&!(entered&(1u<<(reason-1))))++reason;trigger(reason);}
  if(now-last_sensor_motion_>100&&now-last_motion_>=20){last_motion_=now;auto point=motion();point.flags&=~1;acceptMotion(point);}
  if(capturing_&&now-triggered_at_>=uint32_t(c.event_after)*1000){
    capturing_=false;writing_=true;write_offset_=0;event_slot_=index_.event_generation%3;
    event_header_={0x33545645,index_.event_generation+1,index_.session,triggered_at_,event_count_points_,reason_,crc16(event_,event_count_points_*sizeof(MotionRecord)),0};
    event_header_.crc=crc16(&event_header_,offsetof(EventHeader,crc));
    uint32_t invalid=0;if(!write(kEventsStart+event_slot_*kEventSlotBytes,&invalid,4)){writing_=false;return;}
  }
  if(writing_){
    const uint32_t total=event_count_points_*sizeof(MotionRecord);const uint32_t count=std::min(uint32_t(120),total-write_offset_);
    if(!write(kEventsStart+event_slot_*kEventSlotBytes+sizeof(EventHeader)+write_offset_,((uint8_t*)event_)+write_offset_,count)){writing_=false;return;}
    write_offset_+=count;
    if(write_offset_==total){
      const bool context_ok=write(event_context::kBase+event_slot_*event_context::kStride,&event_context_,sizeof(event_context_));
      if(context_ok&&write(kEventsStart+event_slot_*kEventSlotBytes,&event_header_,sizeof(event_header_))){++index_.event_generation;commit();event_count_=std::min<uint8_t>(3,event_count_+1);}writing_=false;
    }
  }
  if(c.continuous_record && now-last_summary_>=uint32_t(c.record_seconds)*1000){
    last_summary_=now;PedalRecord pedal{};const auto record=snapshot(pedal);
    if(write(drive_record::pedalAddress(index_.head),&pedal,sizeof(pedal))&&write(kSummaryStart+index_.head*sizeof(record),&record,sizeof(record))){index_.head=(index_.head+1)%kSummaryCount;index_.count=std::min(kSummaryCount,index_.count+1);++index_.next_sequence;commit();model_.data.record_count=index_.count;}
  }
  if(model_.sampleCount()){
    const auto& sample=model_.sample(model_.sampleCount()-1);
    if(sample.at!=last_trend_at_){
      struct __attribute__((packed)) StoredTrend {uint32_t session,at;float value;uint8_t metric,valid;uint16_t crc;} record={index_.session,sample.at,sample.value,c.trend_metric,uint8_t(sample.valid),0};
      record.crc=crc16(&record,14);
      if(write(kTrendStart+index_.trend_head*16,&record,16)){index_.trend_head=(index_.trend_head+1)%(kTrendBytes/16);index_.trend_count=std::min(kTrendBytes/16,index_.trend_count+1);commit();last_trend_at_=sample.at;}
    }
  }
}
bool DriveRecorder::readHistory(uint32_t back,DriveRecord& record,PedalRecord* pedal){if(back>=index_.count)return false;const uint32_t slot=(index_.head+kSummaryCount-1-back)%kSummaryCount;if(!read(kSummaryStart+slot*sizeof(record),&record,sizeof(record))||record.sequence!=index_.next_sequence-1-back)return false;PedalRecord extension{};if(record.flags&drive_record::kPedalExtension){if(!read(drive_record::pedalAddress(slot),&extension,sizeof(extension)))return false;}if(record.crc!=drive_record::checksum(record,(record.flags&drive_record::kPedalExtension)?&extension:nullptr))return false;if(pedal)*pedal=extension;return true;}
bool DriveRecorder::readEvent(uint8_t slot,EventHeader& h){if(slot>=3)return false;return read(kEventsStart+slot*kEventSlotBytes,&h,sizeof(h))&&h.magic==0x33545645&&h.count<=751&&h.count>0&&h.crc==crc16(&h,offsetof(EventHeader,crc));}
bool DriveRecorder::readEventPoint(uint8_t slot,uint16_t point,MotionRecord& record){EventHeader h;if(!readEvent(slot,h)||point>=h.count)return false;return read(kEventsStart+slot*kEventSlotBytes+sizeof(h)+point*sizeof(record),&record,sizeof(record));}
bool DriveRecorder::clear(){capturing_=writing_=false;index_.head=index_.count=index_.trend_head=index_.trend_count=0;index_.event_generation=0;event_count_=0;uint32_t invalid=0;bool ok=true;for(uint8_t i=0;i<3;++i)ok=write(kEventsStart+i*kEventSlotBytes,&invalid,4)&&ok;model_.data.record_count=0;return commit()&&ok;}

void DriveRecorder::sensorSample(uint32_t at){
  if(writes_paused_)return;
  last_sensor_motion_=millis();
  if(next_sensor_sample_&&int32_t(at-next_sensor_sample_)<0)return;
  next_sensor_sample_=at+(20-at%20);
  auto point=motion();point.at=at;acceptMotion(point);
}
void DriveRecorder::acceptMotion(const MotionRecord& point){
  if(capturing_&&event_count_points_<751)event_[event_count_points_++]=point;
  pre_[pre_head_]=point;pre_head_=(pre_head_+1)%251;pre_count_=std::min<uint16_t>(251,pre_count_+1);
  const float g=hypotf(point.gx/1000.f,point.gy/1000.f);
  if(model_.config.event_enabled&&(point.flags&1)){if(g<model_.config.event_g*.75f)event_armed_=true;if(event_armed_&&g>model_.config.event_g){trigger(100);event_armed_=false;}}
}
