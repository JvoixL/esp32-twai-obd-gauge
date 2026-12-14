#pragma once

#include <Arduino.h>
#include "ble_elm327.hpp"
#include "vehicle_data.hpp"

#ifndef GAUGE_HOST_PREVIEW
#include <WiFi.h>
#endif

// TCP transport for Wi-Fi ELM327 adapters. The gateway and fixed addresses
// are candidates until a connection succeeds. UdsClient handles CAN decoding.
class WifiElm327 {
 public:
  explicit WifiElm327(VehicleData& data):data_(data){}
  void setEnabled(bool enabled);
  void update();
  bool sendCanFrame(uint32_t request_id,uint32_t response_id,const uint8_t* bytes,uint8_t length);
  bool popFrame(ObdCanFrame& frame);
  bool takeCommandError(){const bool value=command_error_;command_error_=false;return value;}
  bool ready() const{return data_.obd_link.ready;}

 private:
  enum class Phase:uint8_t {kOff,kAssociating,kConnecting,kInitializing,kReady,kCommand};
  VehicleData& data_;
  Phase phase_=Phase::kOff;
  bool enabled_=false,command_error_=false;
  uint8_t ssid_index_=0,tcp_candidate_=0,init_step_=0,setup_step_=0,request_length_=0;
  uint32_t phase_at_=0,retry_after_=0,command_at_=0,init_next_at_=0;
  uint32_t current_header_=0,current_filter_=0,current_flow_header_=0;
  uint32_t pending_header_=0,pending_filter_=0;
  uint8_t pending_request_[8]={};
  char rx_[768]={};size_t rx_length_=0;
  ObdCanFrame frames_[16]={};uint8_t frame_head_=0,frame_tail_=0;
#ifndef GAUGE_HOST_PREVIEW
  WiFiClient client_;
#endif
  void start();
  void stop(const char* status,bool shut_radio=true);
  void retry(const char* status);
  void setStatus(const char* status);
  bool writeCommand(const char* command);
  void sendNextInit();
  void sendPendingStep();
  bool connectNextEndpoint();
  void processIncoming();
  void parseResponse();
  void parseLine(char* line);
  void commandComplete();
  bool queueFrame(uint32_t id,const uint8_t* bytes,uint8_t length);
};
