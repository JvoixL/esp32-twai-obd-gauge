#pragma once

#include <Arduino.h>
#include "vehicle_data.hpp"

#ifndef GAUGE_HOST_PREVIEW
class BLEClient;
class BLEScan;
class BLEScanResults;
class BLERemoteCharacteristic;
class BLEAdvertisedDevice;
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

struct ObdCanFrame {
  uint32_t id=0;
  uint8_t length=0;
  uint8_t data[8]={};
};

// BLE serial transport for ELM327-compatible adapters, using GATT.
// It exposes raw ISO-TP CAN frames so UdsClient's
// existing validation, 0x21 backoff and decoders remain the single data path.
class BleElm327 {
 public:
  explicit BleElm327(VehicleData& data):data_(data){}
  void setEnabled(bool enabled);
  void update();
  bool sendCanFrame(uint32_t request_id,uint32_t response_id,const uint8_t* bytes,uint8_t length);
  bool popFrame(ObdCanFrame& frame);
  bool takeCommandError(){const bool error=command_error_;command_error_=false;return error;}
  bool ready() const{return data_.obd_link.ready;}

 private:
  enum class Phase:uint8_t {kOff,kScanning,kConnecting,kInitializing,kReady,kCommand};
  VehicleData& data_;
  Phase phase_=Phase::kOff;
  bool enabled_=false,scan_in_progress_=false,scan_complete_=false;
  uint32_t last_scan_at_=0,scan_started_at_=0,retry_after_=0,command_at_=0,current_header_=0,current_filter_=0,current_flow_header_=0;
  uint32_t init_next_at_=0;
  uint8_t retry_level_=0;
  bool command_error_=false;
  uint8_t init_step_=0,ate0_retries_=0,request_length_=0,setup_step_=0;
  uint32_t pending_header_=0,pending_filter_=0;
  uint8_t pending_request_[8]={};
  char rx_[768]={};size_t rx_length_=0;
  uint8_t notify_rx_[1024]={};
  volatile uint16_t notify_head_=0,notify_tail_=0;
  ObdCanFrame frames_[16]={};uint8_t frame_head_=0,frame_tail_=0;
#ifndef GAUGE_HOST_PREVIEW
  BLEClient* client_=nullptr;
  BLEScan* scan_=nullptr;
  BLERemoteCharacteristic* notify_=nullptr;
  BLERemoteCharacteristic* write_=nullptr;
  BLEAdvertisedDevice* target_=nullptr;
  volatile bool connect_task_running_=false,connect_task_done_=false;
  volatile bool connect_task_success_=false,stop_requested_=false;
  portMUX_TYPE notify_mux_=portMUX_INITIALIZER_UNLOCKED;
  static BleElm327* callback_owner_;
  static void scanCompleteCallback(BLEScanResults);
  static void notifyCallback(BLERemoteCharacteristic*,uint8_t*,size_t,bool);
  static void connectTaskEntry(void* owner);
  bool selectTarget();
  bool connectTarget();
  bool startConnectTask();
#endif
  void start();
  void stop(const char* status);
  void scheduleRetry(const char* reason);
  void setStatus(const char* status);
  bool writeCommand(const char* command);
  void onBytes(const uint8_t* bytes,size_t length);
  void processIncoming();
  void parseResponse();
  void parseLine(char* line);
  void commandComplete();
  void sendNextInit();
  void sendPendingStep();
  bool queueFrame(uint32_t id,const uint8_t* bytes,uint8_t length);
};
