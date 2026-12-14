#include "lamp_test.hpp"

#include <algorithm>
#include <cstring>

namespace {
constexpr uint16_t kDids[] = {0x094F, 0x0951, 0x0950};
constexpr uint8_t kControlParameters[] = {0x00, 0x00, 0x02};
constexpr const char* kLampNames[] = {"REAR", "REVERSE", "FRONT"};
}

bool LampTest::send(const uint8_t* bytes) {
  twai_message_t frame = {};
  frame.identifier = 0x70E;
  frame.data_length_code = 8;
  memcpy(frame.data, bytes, 8);
  return twai_transmit(&frame, pdMS_TO_TICKS(1)) == ESP_OK;
}

uint16_t LampTest::did() const { return kDids[slot_]; }
uint8_t LampTest::parameter() const { return kControlParameters[slot_]; }
bool LampTest::multiFrame() const { return slot_ != 0; }
bool LampTest::onPhase(Phase phase) const {
  return phase == Phase::kOnWaitFlow || phase == Phase::kOnSendCf ||
         phase == Phase::kOnWaitResponse || phase == Phase::kOnWaitResponseCf;
}

uint32_t LampTest::nextDwellMs(bool after_on) const {
  const auto& timing = data_.lamp_timing[slot_];
  return after_on ? timing.on_ms : timing.return_ms;
}

void LampTest::inputs(bool permitted, uint8_t visible_group) {
  const uint8_t toggles = data_.lamp_toggle_requests;
  data_.lamp_toggle_requests = 0;
  for (uint8_t i = 0; i < VehicleData::kLampTestModeCount; ++i) {
    if (!(toggles & (1u << i))) continue;
    const uint8_t bit = 1u << i;
    if (data_.lamp_test_mask & bit) {
      data_.lamp_test_mask &= ~bit;
      data_.lamp_release_mask |= bit;
      data_.lamp_test[i].status = "STOPPING";
    } else if (permitted && i == visible_group &&
               !data_.lamp_test_mask && !data_.lamp_release_mask &&
               phase_ == Phase::kIdle) {
      slot_ = i;
      session_ready_ = false;
      release_attempts_ = 0;
      data_.lamp_test_mask = bit;
      auto& state=data_.lamp_test[i];
      state.responses=state.cycles=state.last_ms=0;
      state.on_latency_ms=state.return_latency_ms=0;
      state.actual_period_ms=state.last_on_ack_at=0;
      state.effective_hz_x100=0;state.nrc=0;
      state.commanded_on=false;state.status="STARTING";
      next_at_ = millis();
    } else {
      data_.lamp_test[i].status = permitted ? "BUSY" : "WIRED ONLY";
    }
  }
  const bool page_changed = data_.lamp_test_mask &&
                             slot_ != visible_group;
  if ((!permitted || page_changed) &&
      (data_.lamp_test_mask || phase_ != Phase::kIdle)) {
    data_.lamp_release_mask |= data_.lamp_test_mask;
    data_.lamp_test_mask = 0;
    data_.lamp_test[slot_].status = "STOPPING";
  }
}

void LampTest::fail(uint8_t nrc) {
  auto& state = data_.lamp_test[slot_];
  const uint8_t bit = 1u << slot_;
  state.last_ms = millis() - started_;
  state.nrc = nrc;
  const Phase failed_phase = phase_;
  phase_ = Phase::kIdle;

  if (failed_phase == Phase::kSession) {
    data_.lamp_test_mask &= ~bit;
    data_.lamp_release_mask &= ~bit;
    state.status = "SESSION FAILED";
  } else if (onPhase(failed_phase)) {
    data_.lamp_test_mask &= ~bit;
    data_.lamp_release_mask |= bit;
    state.status = "ERROR / RELEASE";
    next_at_ = millis();
  } else {
    data_.lamp_test_mask &= ~bit;
    data_.lamp_release_mask |= bit;
    if (release_attempts_ < 2) {
      state.status = "RELEASE RETRY";
      next_at_ = millis();
    } else {
      data_.lamp_release_mask &= ~bit;
      state.status = "RELEASE FAILED";
    }
  }
  Serial.printf(
      "LAMP_TEST did=%04X mode=%s command=%s ok=0 nrc=%02X ms=%lu cycles=%lu\n",
      did(), kLampNames[slot_],
      failed_phase == Phase::kSession ? "SESSION" :
      onPhase(failed_phase) ? "ON" : "RETURN", nrc,
      static_cast<unsigned long>(state.last_ms),
      static_cast<unsigned long>(state.cycles));
}

void LampTest::completeSession() {
  auto& state = data_.lamp_test[slot_];
  state.last_ms = millis() - started_;
  ++state.responses;
  state.nrc = 0;
  session_ready_ = true;
  phase_ = Phase::kIdle;
  next_at_ = millis();
  state.status = (data_.lamp_test_mask & (1u << slot_))
                     ? "SESSION ACK" : "STOPPING";
  Serial.printf(
      "LAMP_TEST did=%04X mode=%s command=SESSION ok=1 nrc=00 ms=%lu cycles=%lu\n",
      did(), kLampNames[slot_],
      static_cast<unsigned long>(state.last_ms),
      static_cast<unsigned long>(state.cycles));
}

void LampTest::completeControl(bool turning_on) {
  auto& state = data_.lamp_test[slot_];
  const uint8_t bit = 1u << slot_;
  const bool was_on = state.commanded_on;
  const uint32_t now=millis();
  state.last_ms = now - started_;
  ++state.responses;
  state.nrc = 0;
  state.commanded_on = turning_on;
  phase_ = Phase::kIdle;
  if (turning_on) {
    state.on_latency_ms=state.last_ms;
    if(state.last_on_ack_at){
      const uint32_t measured=now-state.last_on_ack_at;
      state.actual_period_ms=state.actual_period_ms
          ? (state.actual_period_ms*3+measured+2)/4 : measured;
      state.effective_hz_x100=state.actual_period_ms
          ? uint16_t(std::min<uint32_t>(65535,100000UL/state.actual_period_ms)) : 0;
    }
    state.last_on_ack_at=now;
    next_at_ = now + nextDwellMs(true);
    state.status = (data_.lamp_test_mask & bit) ? "ON ACK" : "STOPPING";
  } else {
    state.return_latency_ms=state.last_ms;
    if (was_on) ++state.cycles;
    release_attempts_ = 0;
    data_.lamp_release_mask &= ~bit;
    if (data_.lamp_test_mask & bit) {
      next_at_ = now + nextDwellMs(false);
      state.status = "RELEASE ACK";
    } else {
      session_ready_ = false;
      state.status = "STOPPED";
    }
  }
  Serial.printf(
      "LAMP_TEST did=%04X mode=%s command=%s ok=1 nrc=00 ms=%lu cycles=%lu\n",
      did(), kLampNames[slot_], turning_on ? "ON" : "RETURN",
      static_cast<unsigned long>(state.last_ms),
      static_cast<unsigned long>(state.cycles));
}

bool LampTest::update(bool bus_online) {
  const uint32_t now = millis();
  const uint8_t bit = 1u << slot_;
  if (phase_ != Phase::kIdle) {
    if (!bus_online) {
      const Phase interrupted = phase_;
      phase_ = Phase::kIdle;
      if (interrupted == Phase::kSession) {
        data_.lamp_test_mask &= ~bit;
        data_.lamp_release_mask &= ~bit;
        data_.lamp_test[slot_].status = "WAIT BUS";
      } else {
        data_.lamp_test_mask &= ~bit;
        data_.lamp_release_mask |= bit;
        data_.lamp_test[slot_].status = "RELEASE WAIT BUS";
      }
      return true;
    }
    if (phase_ == Phase::kOnSendCf &&
        static_cast<int32_t>(now - send_at_) >= 0) {
      const uint8_t continuation[] =
          {0x21, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, 0x55};
      phase_ = Phase::kOnWaitResponse;
      if (!send(continuation)) fail();
      return true;
    }
    if (static_cast<int32_t>(now - deadline_) >= 0) fail();
    return true;
  }
  if (!bus_online) {
    if (data_.lamp_test_mask) {
      data_.lamp_release_mask |= data_.lamp_test_mask;
      data_.lamp_test_mask = 0;
    }
    if (data_.lamp_release_mask)
      data_.lamp_test[slot_].status = "RELEASE WAIT BUS";
    return data_.lamp_release_mask != 0;
  }
  if (!data_.lamp_test_mask && !data_.lamp_release_mask) return false;
  if (static_cast<int32_t>(now - next_at_) < 0 && !data_.lamp_release_mask)
    return true;

  started_ = now;
  deadline_ = now + 450;
  data_.lamp_test[slot_].nrc = 0;
  if (!session_ready_ && data_.lamp_test_mask) {
    const uint8_t session[] =
        {0x02, 0x10, 0x03, 0x55, 0x55, 0x55, 0x55, 0x55};
    phase_ = Phase::kSession;
    data_.lamp_test[slot_].status = "SESSION";
    if (!send(session)) fail();
    return true;
  }

  auto& state = data_.lamp_test[slot_];
  const uint16_t active_did = did();
  if (data_.lamp_release_mask || state.commanded_on) {
    const uint8_t release[] = {0x04, 0x2F, uint8_t(active_did >> 8),
                               uint8_t(active_did), 0x00, 0x55, 0x55, 0x55};
    phase_ = Phase::kReturn;
    ++release_attempts_;
    state.status = "RELEASE SENT";
    if (!send(release)) fail();
  } else if (!multiFrame()) {
    const uint8_t on[] =
        {0x06, 0x2F, 0x09, 0x4F, 0x03, 0x05, 0x00, 0x55};
    phase_ = Phase::kOnWaitResponse;
    state.status = "ON SENT";
    if (!send(on)) fail();
  } else {
    const uint8_t first[] = {0x10, 0x08, 0x2F, 0x09,
                             uint8_t(active_did), 0x03, 0x05, parameter()};
    phase_ = Phase::kOnWaitFlow;
    flow_waits_ = 0;
    state.status = "WAIT FLOW";
    if (!send(first)) fail();
  }
  return true;
}

bool LampTest::handle(const twai_message_t& frame) {
  if (phase_ == Phase::kIdle || frame.identifier != 0x778 || frame.extd ||
      frame.rtr || !frame.data_length_code)
    return false;
  const auto* b = frame.data;
  const uint8_t n = frame.data_length_code;
  const uint8_t service = phase_ == Phase::kSession ? 0x10 : 0x2F;
  if (n >= 4 && b[0] == 0x03 && b[1] == 0x7F && b[2] == service) {
    if (b[3] == 0x78) deadline_ = millis() + 900;
    else fail(b[3]);
    return true;
  }
  if (phase_ == Phase::kSession) {
    if (n >= 3 && b[0] >= 0x02 && b[1] == 0x50 && b[2] == 0x03)
      completeSession();
    return true;
  }
  if (phase_ == Phase::kOnWaitFlow && (b[0] >> 4) == 0x03) {
    const uint8_t flow_status = b[0] & 0x0F;
    if (flow_status == 1 && ++flow_waits_ <= 3) {
      deadline_ = millis() + 450;
      return true;
    }
    if (flow_status != 0 || n < 3 ||
        (b[2] > 0x7F && (b[2] < 0xF1 || b[2] > 0xF9))) {
      fail();
      return true;
    }
    const uint32_t delay_ms = b[2] <= 0x7F ? b[2] : 1;
    send_at_ = millis() + delay_ms;
    phase_ = Phase::kOnSendCf;
    return true;
  }
  const uint16_t active_did = did();
  if (phase_ == Phase::kOnWaitResponse) {
    if (!multiFrame()) {
      if (n >= 7 && b[0] == 0x06 && b[1] == 0x6F && b[2] == 0x09 &&
          b[3] == uint8_t(active_did) && b[4] == 0x03 &&
          b[5] == 0x05 && b[6] == parameter())
        completeControl(true);
    } else if (n == 8 && b[0] == 0x10 && b[1] == 0x08 &&
               b[2] == 0x6F && b[3] == 0x09 &&
               b[4] == uint8_t(active_did) && b[5] == 0x03 &&
               b[6] == 0x05 && b[7] == parameter()) {
      const uint8_t flow[] =
          {0x30, 0x00, 0x00, 0x55, 0x55, 0x55, 0x55, 0x55};
      if (!send(flow)) fail();
      else {
        phase_ = Phase::kOnWaitResponseCf;
        deadline_ = millis() + 450;
      }
    }
    return true;
  }
  if (phase_ == Phase::kOnWaitResponseCf) {
    if (n >= 3 && b[0] == 0x21 && b[1] == 0x00 && b[2] == 0x00)
      completeControl(true);
    return true;
  }
  if (phase_ == Phase::kReturn && n >= 5 && b[0] == 0x04 &&
      b[1] == 0x6F && b[2] == 0x09 &&
      b[3] == uint8_t(active_did) && b[4] == 0x00)
    completeControl(false);
  return true;
}
