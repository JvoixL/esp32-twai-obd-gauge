#pragma once

#include <Arduino.h>
#include <driver/twai.h>

#include "gauge_model.hpp"
#include "ble_elm327.hpp"
#include "wifi_elm327.hpp"
#include "lamp_test.hpp"

class UdsClient {
 public:
  explicit UdsClient(GaugeModel& model) : data_(model.data), model_(model), ble_(model.data), wifi_(model.data), lamp_(model.data) {}

  bool begin(int tx_pin, int rx_pin);
  void update(uint8_t visible_page);
  void setPaused(bool paused);
  bool paused() const{return paused_;}

 private:
  struct PollJob {
    uint32_t request_id;
    uint32_t response_id;
    uint16_t did;
    uint16_t foreground_ms;
    uint16_t background_ms;
    uint32_t next_due_at;
    uint32_t page_mask;
    uint32_t metric_mask;
  };

  enum class FailureKind : uint8_t { kTimeout, kBusy, kError };

  bool sendReadDid(const PollJob& job);
  bool pollAllowed(const PollJob& job,uint8_t visible_page,uint32_t now) const;
  bool sendFrame(uint32_t id, const uint8_t* bytes);
  void receiveFrames();
  void receiveWirelessFrames();
  void handleFrame(const twai_message_t& message);
  void finishTransaction();
  void failTransaction(FailureKind kind = FailureKind::kError);
  void decode(uint16_t did, const uint8_t* data, size_t length);
  void updateGaugeBoost(uint32_t now);
  uint16_t periodFor(const PollJob& job, uint32_t pages,
                     uint32_t metrics) const;
  bool foregroundFor(const PollJob& job, uint32_t pages,
                     uint32_t metrics) const;
  int ecuIndex(uint32_t request_id) const;
  bool ecuReady(int index, uint32_t now) const;
  void noteRequest(int index);
  void noteBusy(int index, uint32_t now);
  void updateBusLoad(uint32_t now);

  void processPayload(const uint8_t* bytes,size_t length);
  bool startSpecial();
  VehicleData& data_;
  GaugeModel& model_;
  BleElm327 ble_;
  WifiElm327 wifi_;
  LampTest lamp_;
  bool running_=false;
  bool paused_=false;
  uint8_t source_=255;
  uint8_t service_=0x22,special_=0,palette_stage_=0,dtc_stage_=0;
  uint32_t started_at_=0,last_request_=0,backoff_until_=0,last_status_=0;
  uint32_t last_5f_request_at_=0,last_58xd_request_at_=0;
  bool have_5f_request_=false,have_58xd_request_=false;
  uint16_t palette_staging_[30]={};
  uint8_t palette_count_staging_=0;
  uint8_t palette_extension_retries_=0;
  bool palette_extension_unsupported_=false;
  int active_job_ = -1;
  uint32_t active_request_id_ = 0;
  uint32_t active_response_id_ = 0;
  uint16_t active_did_ = 0;
  uint32_t deadline_at_ = 0;
  uint16_t expected_length_ = 0;
  uint16_t received_length_ = 0;
  uint8_t next_sequence_ = 1;
  uint8_t payload_[256] = {};
  size_t round_robin_ = 0;
  int8_t active_ecu_ = -1;
  bool schedule_initialized_ = false;
  uint8_t last_lamp_current_hz_ = 1;
  bool gear_fast_valid_=false,gear_accelerate_=false;
  uint32_t gear_fast_at_=0;
  uint32_t last_page_demand_ = 0, last_metric_demand_ = 0;
  uint32_t frame_bits_window_ = 0;
  uint32_t load_window_at_ = 0;
};
