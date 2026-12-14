#pragma once

#include <Arduino.h>
#include <driver/twai.h>
#include "vehicle_data.hpp"

class LampTest {
 public:
  explicit LampTest(VehicleData& data) : data_(data) {}
  void inputs(bool permitted, uint8_t visible_group);
  bool update(bool bus_online);
  bool handle(const twai_message_t& frame);

 private:
  enum class Phase : uint8_t {
    kIdle,
    kSession,
    kOnWaitFlow,
    kOnSendCf,
    kOnWaitResponse,
    kOnWaitResponseCf,
    kReturn
  };
  bool send(const uint8_t* bytes);
  uint16_t did() const;
  uint8_t parameter() const;
  bool multiFrame() const;
  bool onPhase(Phase phase) const;
  uint32_t nextDwellMs(bool after_on) const;
  void fail(uint8_t nrc = 0);
  void completeSession();
  void completeControl(bool turning_on);

  VehicleData& data_;
  uint32_t next_at_ = 0, started_ = 0, deadline_ = 0, send_at_ = 0;
  uint8_t slot_ = 0, release_attempts_ = 0, flow_waits_ = 0;
  Phase phase_ = Phase::kIdle;
  bool session_ready_ = false;
};
