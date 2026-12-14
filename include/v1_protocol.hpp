#pragma once

#include <Arduino.h>
#include "vehicle_data.hpp"

class V1ProtocolDecoder {
 public:
  void reset();
  void feed(const uint8_t* bytes,size_t length,VehicleData::V1State& state,uint32_t now);
  static size_t startAlertPacket(uint8_t* out,size_t capacity);
  static size_t mutePacket(bool mute,uint8_t* out,size_t capacity);

 private:
  struct Alert {
    VehicleData::V1Band band=VehicleData::V1Band::kNone;
    VehicleData::V1Direction direction=VehicleData::V1Direction::kNone;
    float frequency_ghz=0;
    uint8_t strength=0;
    bool priority=false;
  } alerts_[15];
  bool received_[15]={};
  uint8_t buffer_[96]={};
  size_t buffered_=0;
  void process(const uint8_t* packet,size_t length,VehicleData::V1State& state,uint32_t now);
};
