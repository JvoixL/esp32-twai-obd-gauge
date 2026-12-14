#pragma once

#include <Arduino.h>
#include "v1_protocol.hpp"

#ifndef GAUGE_HOST_PREVIEW
class BLEClient;
class BLEScan;
class BLEScanResults;
class BLERemoteCharacteristic;
class BLEAdvertisedDevice;
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

class V1BleClient {
 public:
  explicit V1BleClient(VehicleData& data):data_(data){}
  bool activate();
  void deactivate();
  void update();
  bool muteCurrentAlert();
  bool unmuteCurrentAlert();
  bool active() const{return data_.v1.active;}

 private:
  VehicleData& data_;
  V1ProtocolDecoder decoder_;
  uint32_t last_scan_at_=0;
  uint32_t last_request_at_=0;
  uint32_t last_write_at_=0;
  uint8_t request_retries_=0;
#ifndef GAUGE_HOST_PREVIEW
  BLEClient* client_=nullptr;
  BLEScan* scan_=nullptr;
  BLERemoteCharacteristic* notify_=nullptr;
  BLERemoteCharacteristic* write_=nullptr;
  BLEAdvertisedDevice* target_=nullptr;
  bool scan_in_progress_=false,scan_complete_=false;
  volatile bool connect_task_running_=false,stop_requested_=false;
  bool selectV1();
  bool connectV1();
  bool startConnectTask();
  static void connectTaskEntry(void* owner);
  void requestAlerts();
  bool writePacket(const uint8_t* bytes,size_t size);
  static V1BleClient* callback_owner_;
  static void scanCompleteCallback(BLEScanResults);
  static void notifyCallback(BLERemoteCharacteristic*,uint8_t*,size_t,bool);
#endif
  void status(const char* text);
  bool setCurrentAlertMuted(bool muted);
};
