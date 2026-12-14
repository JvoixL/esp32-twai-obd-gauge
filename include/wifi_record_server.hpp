#pragma once
#include <WiFi.h>
#include "record_export.hpp"

class WifiRecordServer {
 public:
  WifiRecordServer(GaugeModel& model,DriveRecorder& recorder):model_(model),recorder_(recorder){}
 void update();
 private:
  static constexpr uint32_t kSessionMs=10*60*1000;
  bool start(),capture();
  void stop(bool timed_out=false),httpStep(),route(),prepare(const char* type,int code=200,const char* download=nullptr),error(int code,const char* message);
  bool bodyStep();
  size_t formatRow(char* output,size_t size,uint32_t row,bool csv);
  enum class Body {None,Text,Page,Rows,Events};
  GaugeModel& model_;DriveRecorder& recorder_;
  WiFiServer server_{80,1};WiFiClient client_;
  record_export::Snapshot* copy_=nullptr;
  bool copying_=false,validating_=false,ready_=false,sending_=false,failed_=false;
  uint32_t copied_=0,serial_=0,last_io_=0,started_at_=0;
  char request_[256]={},buffer_[1024]={},text_[768]={};
  uint16_t request_size_=0,headers_size_=0,buffer_size_=0,buffer_sent_=0;
  uint32_t tail_=0;
  Body body_=Body::None;
  uint8_t kind_=0,slot_=0,body_phase_=0;
  bool csv_=false;
  uint32_t row_=0,end_=0,page_offset_=0,emitted_=0;
};
