#pragma once
#include "gauge_model.hpp"
#include "event_context.hpp"

// Explicit, fixed-width disk records. CRC is last; indices commit after records.
struct __attribute__((packed)) DriveRecord {
  uint32_t sequence, session, at;
  uint16_t speed, rpm;
  int16_t coolant, oil, boost;
  uint16_t voltage;
  int16_t gx, gy;
  uint16_t flags, crc;
};
// Pedal data is stored in the otherwise-reserved first 4 KiB of FRAM. Keeping
// it separate preserves the 32-byte summary layout and all existing records.
struct __attribute__((packed)) PedalRecord {
  uint8_t pedal1_raw, pedal2_raw, brake_half_bar_offset;
};
namespace drive_record {
constexpr uint16_t kPedal1Valid=1u<<8,kPedal2Valid=1u<<9,kBrakeValid=1u<<10;
constexpr uint16_t kBrakeSwitchValid=1u<<11,kBrakeLightOn=1u<<12,kPedalExtension=1u<<15;
constexpr uint32_t kPedalLowStart=448,kPedalLowSlots=192,kPedalHighStart=1216;
static_assert(kPedalLowStart+kPedalLowSlots*sizeof(PedalRecord)==1024,"Pedal low region ends at event contexts");
static_assert(kPedalHighStart+(1152-kPedalLowSlots)*sizeof(PedalRecord)==4096,"Pedal high region ends at summaries");
inline uint32_t pedalAddress(uint32_t slot){return slot<kPedalLowSlots?kPedalLowStart+slot*sizeof(PedalRecord):kPedalHighStart+(slot-kPedalLowSlots)*sizeof(PedalRecord);}
inline uint16_t crc(const void* ptr,size_t count,uint16_t value=0xFFFF){const uint8_t* data=(const uint8_t*)ptr;for(size_t i=0;i<count;++i){value^=uint16_t(data[i])<<8;for(int b=0;b<8;++b)value=value&0x8000?(value<<1)^0x1021:value<<1;}return value;}
inline uint16_t checksum(const DriveRecord& record,const PedalRecord* pedal=nullptr){uint16_t value=crc(&record,offsetof(DriveRecord,crc));return (record.flags&kPedalExtension)&&pedal?crc(pedal,sizeof(*pedal),value):value;}
inline float pedalPct(uint8_t raw){return raw*(100.0f/255.0f);}
inline float pedalTravelPct(uint8_t raw){const float value=(int(raw)-36)*(100.0f/180.0f);return value<0?0:value>100?100:value;}
inline float brakeBar(uint8_t raw){return raw*0.5f-8.0f;}
}
struct __attribute__((packed)) MotionRecord {
  uint32_t at;
  int16_t gx, gy, gz, pitch, roll;
  uint16_t flags;
};
struct __attribute__((packed)) EventHeader {
  uint32_t magic, generation, session, at;
  uint16_t count, reason, data_crc, crc;
};
struct TripSummary {
  uint32_t session=0, seconds=0;
  float max_speed=0,max_rpm=0,max_coolant=-1000,max_oil=-1000,max_boost=0,min_voltage=1000;
  float peak_g=0,max_pedal=0,max_brake=-1000;
  bool brake_light_seen=false;
  uint32_t valid_flags=0;
};
class DriveRecorder {
 public:
  struct ExportIndex {uint32_t head,count,session,next_sequence,event_generation,trend_head,trend_count;};
  ExportIndex exportIndex() const {return {index_.head,index_.count,index_.session,index_.next_sequence,index_.event_generation,index_.trend_head,index_.trend_count};}
  // Main-loop-only, bounded reads. Network code never calls Wire from another task.
  bool readExportBytes(uint32_t address,void* data,size_t length);
  explicit DriveRecorder(GaugeModel& model):model_(model){}
  bool begin();
  void update();
  void trigger(uint16_t reason);
  void sensorSample(uint32_t at);
  bool readHistory(uint32_t back,DriveRecord& record,PedalRecord* pedal=nullptr);
  bool readEvent(uint8_t slot,EventHeader& header);
  bool readEventPoint(uint8_t slot,uint16_t index,MotionRecord& record);
  uint8_t eventCount() const { return event_count_; }
  bool recordingEvent() const { return capturing_ || writing_; }
  bool writesPaused() const { return writes_paused_; }
  void setWritesPaused(bool paused) {
    if(writes_paused_==paused)return;
    writes_paused_=paused;model_.data.fram_writes_paused=paused;
    const uint32_t now=millis();
    capturing_=writing_=false;event_count_points_=write_offset_=0;pre_head_=pre_count_=0;
    last_summary_=last_motion_=last_sensor_motion_=now;next_sensor_sample_=0;
    if(model_.sampleCount())last_trend_at_=model_.sample(model_.sampleCount()-1).at;
    uint32_t active=0;for(uint8_t i=0;i<kMetricCount;++i)if(model_.alarm(i))active|=1u<<i;
    previous_alarms_=active;event_armed_=false;
  }
  const TripSummary& trip() const {return trip_;}
  bool clear();
  void reviewEvent(uint8_t slot);
  bool eventReady() const {return review_ready_;}
  const EventHeader& reviewedEvent() const {return review_header_;}
  const EventContext& reviewedContext() const {return review_context_;}
  const String& reviewNotice() const {return review_notice_;}
  const MotionRecord* reviewedPoints() const {return review_;}
  void reviewTrip(uint32_t session);
  void adjacentTrip(int direction);
  const TripSummary& historicalTrip() const {return historical_trip_;}
  bool tripScanning() const {return trip_scanning_;}
 private:
  struct __attribute__((packed)) Index {
    uint32_t magic, generation, head, count, session, next_sequence, event_generation, trend_head, trend_count;
    uint16_t crc;
  } index_={};
  bool read(uint32_t address,void* data,size_t length);
  bool write(uint32_t address,const void* data,size_t length);
  bool commit();
  DriveRecord snapshot(PedalRecord& pedal);
  MotionRecord motion();
  void acceptMotion(const MotionRecord& point);
  void updateTrip();
  GaugeModel& model_;
  TripSummary trip_;
  MotionRecord pre_[251]={},event_[751]={};
  uint16_t pre_head_=0,pre_count_=0,event_count_points_=0;
  uint32_t last_motion_=0,last_summary_=0,triggered_at_=0,write_offset_=0;
  bool capturing_=false,writing_=false,event_armed_=true;
  bool writes_paused_=false;
  uint16_t reason_=0;
  uint8_t event_slot_=0,event_count_=0;
  EventHeader event_header_={};
  EventContext event_context_={},review_context_={};
  String review_notice_;
  uint32_t previous_alarms_=0,last_trend_at_=0;
  uint32_t next_sensor_sample_=0;
  uint32_t last_sensor_motion_=0;
  MotionRecord review_[751]={};
  EventHeader review_header_={};
  bool review_loading_=false,review_ready_=false,trip_scanning_=false;
  uint8_t review_slot_=0;
  uint32_t review_offset_=0,trip_scan_=0,trip_scan_head_=0,trip_scan_count_=0;
  TripSummary historical_trip_;
  bool trip_find_=false;
  int trip_direction_=1;
  uint32_t trip_candidate_=0;
  void updateReview();
};
