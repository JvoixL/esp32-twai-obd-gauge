#include "uds_client.hpp"
#include "environment_decode.hpp"

#include <algorithm>

namespace {

constexpr uint32_t kResponseTimeoutMs = 180;
constexpr uint32_t kPendingTimeoutMs = 900;
constexpr uint32_t kBleResponseTimeoutMs = 1000;
constexpr uint32_t kWifiResponseTimeoutMs = 450;
constexpr uint32_t kForegroundStaggerMs = 0; // No global request-rate ceiling.
constexpr uint32_t kBackgroundStaggerMs = 400; // Startup staggering only, not a rate ceiling.
constexpr uint32_t kCanBitrate = 500000;
constexpr uint32_t kApproxClassicCanFrameBits = 128;
constexpr uint32_t kAmbientPressureFreshMs = 45000;

constexpr uint32_t pageBit(uint8_t page) { return uint32_t(1u) << page; }
constexpr uint32_t metricBit(uint8_t metric) { return uint32_t(1u) << metric; }

uint16_t readU16(const uint8_t* data) {
  return (static_cast<uint16_t>(data[0]) << 8) | data[1];
}

int32_t readI32(const uint8_t* data) {
  const uint32_t raw = (static_cast<uint32_t>(data[0]) << 24) |
                       (static_cast<uint32_t>(data[1]) << 16) |
                       (static_cast<uint32_t>(data[2]) << 8) | data[3];
  return static_cast<int32_t>(raw);
}

int16_t readI16(const uint8_t* data) {
  return static_cast<int16_t>(readU16(data));
}

}  // namespace

bool UdsClient::begin(int tx_pin, int rx_pin) {
  twai_general_config_t general =
      TWAI_GENERAL_CONFIG_DEFAULT(static_cast<gpio_num_t>(tx_pin),
                                  static_cast<gpio_num_t>(rx_pin),
                                  TWAI_MODE_NORMAL);
  // 0586 and 199D deliver 9-10 consecutive ISO-TP frames. The driver
  // default queue holds only five while the UI can be drawing a frame.
  general.rx_queue_len=32;
  const twai_timing_config_t timing = TWAI_TIMING_CONFIG_500KBITS();
  const twai_filter_config_t filter = TWAI_FILTER_CONFIG_ACCEPT_ALL();
  if (twai_driver_install(&general, &timing, &filter) != ESP_OK) {
    return false;
  }
  if (twai_start() != ESP_OK) {
    twai_driver_uninstall();
    return false;
  }
  running_=true;
  data_.can_online = true;
  load_window_at_ = millis();
  return true;
}

void UdsClient::update(uint8_t visible_page) {
  if(!running_)return;
  const bool use_ble=model_.config.data_source==1;
  const bool use_wifi=model_.config.data_source==2;
  const bool wireless=use_ble||use_wifi;
  const bool lamp_page=isLampTestPage(visible_page);
  const bool palette_acquiring=model_.request_palette||palette_stage_||data_.palette_busy;
  lamp_.inputs(!wireless&&!paused_&&lamp_page&&!palette_acquiring,
               lamp_page?visible_page-kLampTestPage:0xFF);
  if(source_!=model_.config.data_source){
    if(source_!=255&&active_job_>=0)failTransaction(FailureKind::kError);
    if(wireless)twai_stop();
    else if(source_==1||source_==2){twai_clear_receive_queue();twai_start();}
    source_=model_.config.data_source;schedule_initialized_=false;
    gear_fast_valid_=gear_accelerate_=false;
    data_.obd_link=VehicleData::ObdLinkState{};
  }
  ble_.setEnabled(use_ble&&!paused_);
  wifi_.setEnabled(use_wifi&&!paused_);
  ble_.update();
  wifi_.update();
  data_.obd_link.paused=paused_;
  if(paused_){data_.can_online=false;return;}
  const uint32_t now = millis();
  if(wireless){
    data_.can_online=use_ble?ble_.ready():wifi_.ready();receiveWirelessFrames();
    // ELM reports unsupported/no-response requests with a prompt but no CAN
    // frame.  Do not hold the single UDS transaction slot until its timeout.
    if(active_job_>=0&&(use_ble?ble_.takeCommandError():wifi_.takeCommandError()))failTransaction(FailureKind::kError);
  }
  else if(now-last_status_>=100){last_status_=now;twai_status_info_t status={};if(twai_get_status_info(&status)==ESP_OK){
    data_.bus_errors=status.bus_error_count;
    data_.can_rx_missed=status.rx_missed_count;
    data_.can_rx_overrun=status.rx_overrun_count;
    data_.can_online=status.state==TWAI_STATE_RUNNING;
    if(status.state==TWAI_STATE_BUS_OFF){if(active_job_>=0)failTransaction(FailureKind::kError);twai_initiate_recovery();}
    else if(status.state==TWAI_STATE_STOPPED){if(twai_start()==ESP_OK){++data_.bus_recoveries;data_.can_online=true;backoff_until_=now+500;}}
  }}
  if(!data_.can_online){
    if(!wireless)lamp_.update(false);
    return;
  }
  if(!wireless)receiveFrames();
  updateBusLoad(now);

  if (active_job_ >= 0) {
    if (static_cast<int32_t>(now - deadline_at_) >= 0 || now-started_at_>=3000) {
      failTransaction(FailureKind::kTimeout);
    }
    return;
  }

  if(!wireless&&!palette_acquiring&&lamp_.update(true))return;

  if(int32_t(now-backoff_until_)<0)return;
  static PollJob jobs[] = {
      {0x7E0, 0x7E8, 0xF405, 20000, 30000, 0, pageBit(0) | pageBit(4), metricBit(0)},
      {0x7E0, 0x7E8, 0x11BD, 20000, 30000, 0, pageBit(0), metricBit(1)},
      {0x710, 0x77A, 0x2A07, 1000, 10000, 0, pageBit(1), metricBit(5)},
      {0x710, 0x77A, 0x2A09, 250, 10000, 0, pageBit(1), metricBit(6)},
      {0x7E0, 0x7E8, 0x101C, 2000, 15000, 0, pageBit(2), metricBit(2)},
      {0x710, 0x77A, 0x2A0A, 20000, 30000, 0, pageBit(2), metricBit(7)},
      {0x714, 0x77E, 0x22D2, 250, 1000, 0,
       pageBit(3) | pageBit(4), metricBit(4)},
      {0x70B, 0x775, 0x18A0, 10000, 60000, 0, pageBit(5), metricBit(13) | metricBit(17)},
      {0x70B, 0x775, 0x18A1, 10000, 60000, 0, pageBit(5), metricBit(14) | metricBit(18)},
      {0x70B, 0x775, 0x18A2, 10000, 60000, 0, pageBit(5), metricBit(15) | metricBit(19)},
      {0x70B, 0x775, 0x18A3, 10000, 60000, 0, pageBit(5), metricBit(16) | metricBit(20)},
      {0x714, 0x77E, 0x22D1, 250, 3000, 0, pageBit(6) | pageBit(14), metricBit(3)},
      {0x7E0, 0x7E8, 0x1010, 250, 10000, 0, pageBit(14), metricBit(22)},
      {0x7E0, 0x7E8, 0x14CB, 500, 5000, 0, pageBit(6), 0},
      {0x7E0, 0x7E8, 0x16D5, 200, 5000, 0, pageBit(6), 0},
      {0x773, 0x7DD, 0x2430, 10000, 60000, 0, pageBit(7), 0},
      {0x773, 0x7DD, 0x2431, 10000, 30000, 0, pageBit(7), 0},
      {0x70E, 0x778, 0x1953, 20000, 30000, 0, pageBit(8), metricBit(10) | metricBit(11)},
      {0x7E0, 0x7E8, 0x11F0, 250, 5000, 0, pageBit(9), metricBit(8) | metricBit(21)},
      {0x7E0, 0x7E8, 0x1509, 30000, 30000, 0, 0, 0},
      {0x7E0, 0x7E8, 0xF40F, 20000, 30000, 0, pageBit(9), metricBit(9)},
      {0x7E0, 0x7E8, 0xF449, 200, 10000, 0, pageBit(kPedalPage), 0},
      {0x7E0, 0x7E8, 0xF44A, 1000, 15000, 0, pageBit(kPedalPage), 0},
      {0x713, 0x77D, 0x1816, 200, 10000, 0, pageBit(kPedalPage) | pageBit(12), 0},
      {0x714, 0x77E, 0x2216, 60000, 60000, 0, pageBit(10), 0},
      {0x714, 0x77E, 0x2217, 60000, 60000, 0, pageBit(10), 0},
      {0x773, 0x7DD, 0x02C2, 10000, 10000, 0, 0, 0},
      {0x773, 0x7DD, 0x02C1, 10000, 10000, 0, 0, 0},
      {0x70E, 0x778, 0x199D, 1000, 1000, 0, pageBit(kLampCurrentPage), 0},
      {0x710, 0x77A, 0x1F07, 100, 100, 0, pageBit(kPaddleTestPage), 0},
  };
  constexpr size_t count = sizeof(jobs) / sizeof(jobs[0]);

  const uint32_t page_demand=model_.foregroundPages(visible_page);
  const uint32_t metric_demand=model_.foregroundMetrics(visible_page);
  if(gear_accelerate_){
    for(auto& job:jobs)if(job.did==0x14CB&&foregroundFor(job,page_demand,metric_demand))job.next_due_at=now;
    gear_accelerate_=false;
  }
  if(!schedule_initialized_){
    uint32_t foreground_slot=0,background_slot=0;
    for(auto& job:jobs){
      const bool foreground=foregroundFor(job,page_demand,metric_demand);
      job.next_due_at=foreground?now+foreground_slot++*kForegroundStaggerMs
                                :now+1000+background_slot++*kBackgroundStaggerMs;
    }
    schedule_initialized_=true;last_page_demand_=page_demand;last_metric_demand_=metric_demand;
  }else if(page_demand!=last_page_demand_||metric_demand!=last_metric_demand_){
    uint32_t foreground_slot=0;
    for(auto& job:jobs){
      const bool was=foregroundFor(job,last_page_demand_,last_metric_demand_);
      const bool foreground=foregroundFor(job,page_demand,metric_demand);
      if(foreground){
        const uint32_t accelerated=now+foreground_slot++*kForegroundStaggerMs;
        if(int32_t(accelerated-job.next_due_at)<0)job.next_due_at=accelerated;
      }else if(!foreground&&was)job.next_due_at=now+job.background_ms;
    }
    last_page_demand_=page_demand;last_metric_demand_=metric_demand;
  }
  if(last_lamp_current_hz_!=model_.lamp_current_hz){
    last_lamp_current_hz_=model_.lamp_current_hz;
    for(auto& job:jobs)if(job.did==0x199D)job.next_due_at=now;
  }

  if(startSpecial())return;

  int selected=-1;float best=-1;
  for(size_t checked=0;checked<count;++checked){const size_t i=(round_robin_+checked)%count;auto& job=jobs[i];const int ecu=ecuIndex(job.request_id);if(!pollAllowed(job,visible_page,now)||!ecuReady(ecu,now)||int32_t(now-job.next_due_at)<0)continue;
    const uint32_t period=periodFor(job,page_demand,metric_demand);const uint32_t late=now-job.next_due_at;const float score=float(late)/period+(foregroundFor(job,page_demand,metric_demand)?2.0f:0.0f);if(score>best){best=score;selected=i;}}
  if(selected<0)return;auto& job=jobs[selected];active_job_=selected;active_request_id_=job.request_id;active_response_id_=job.response_id;active_did_=job.did;service_=0x22;special_=0;
  job.next_due_at=now+periodFor(job,page_demand,metric_demand);round_robin_=(selected+1)%count;last_request_=started_at_=now;active_ecu_=ecuIndex(job.request_id);
  if(job.request_id==0x773){last_5f_request_at_=now;have_5f_request_=true;}
  if(job.request_id==0x773&&job.did==0x02C2){last_58xd_request_at_=now;have_58xd_request_=true;}
  const uint32_t response_timeout=use_ble?kBleResponseTimeoutMs:use_wifi?kWifiResponseTimeoutMs:kResponseTimeoutMs;
  if(sendReadDid(job)){++data_.uds_requests;noteRequest(active_ecu_);deadline_at_=now+response_timeout;}
  else{++data_.uds_error;failTransaction(FailureKind::kError);backoff_until_=now+100;}

}

bool UdsClient::pollAllowed(const PollJob& job,uint8_t visible_page,uint32_t now) const {
  if(job.did==0x199D)return visible_page==kLampCurrentPage;
  if(job.did==0x1F07)return visible_page==kPaddleTestPage;
  if(job.request_id!=0x773)return true;
  // Read the lighting proxy only while the V1 display can use it.
  if(job.did==0x02C1&&!data_.v1.active)return false;
  // Gate before selection; do not throttle ISO-TP flow control for an active read.
  if((job.did==0x2430||job.did==0x2431)&&visible_page!=7)return false;
  if(job.did==0x02C2){
    if(!model_.config.auto_brightness)return false;
    if(have_58xd_request_&&uint32_t(now-last_58xd_request_at_)<10000)return false;
  }
  return !have_5f_request_||uint32_t(now-last_5f_request_at_)>=1000;
}

uint16_t UdsClient::periodFor(const PollJob& job, uint32_t pages,
                              uint32_t metrics) const {
  if(job.did==0x199D)return 1000/model_.lamp_current_hz;
  if(!foregroundFor(job,pages,metrics))return job.background_ms;
  if(job.did==0x14CB&&gear_fast_valid_&&uint32_t(millis()-gear_fast_at_)<3000)return 200;
  return job.foreground_ms;
}

bool UdsClient::foregroundFor(const PollJob& job, uint32_t pages,
                              uint32_t metrics) const {
  return (job.page_mask&pages)||(job.metric_mask&metrics);
}

bool UdsClient::sendReadDid(const PollJob& job) {
  const uint8_t frame[8] = {0x03, 0x22,
                            static_cast<uint8_t>(job.did >> 8),
                            static_cast<uint8_t>(job.did), 0x55, 0x55, 0x55,
                            0x55};
  expected_length_ = 0;
  received_length_ = 0;
  next_sequence_ = 1;
  const bool sent=sendFrame(job.request_id, frame);
  if(sent&&(job.did==0x11F0||job.did==0x1509)){
    auto& diagnostic=data_.pressure_diagnostics[job.did==0x11F0?0:1];
    ++diagnostic.requests;diagnostic.requested_at=millis();diagnostic.last_nrc=0;
  }
  return sent;
}

bool UdsClient::sendFrame(uint32_t id, const uint8_t* bytes) {
  if(model_.config.data_source==1)return ble_.sendCanFrame(id,active_response_id_,bytes,8);
  if(model_.config.data_source==2)return wifi_.sendCanFrame(id,active_response_id_,bytes,8);
  twai_message_t message = {};
  message.identifier = id;
  message.data_length_code = 8;
  memcpy(message.data, bytes, 8);
  if (twai_transmit(&message, pdMS_TO_TICKS(5)) != ESP_OK) {
    return false;
  }
  frame_bits_window_ += kApproxClassicCanFrameBits;
  return true;
}

void UdsClient::setPaused(bool paused){
  if(paused_==paused)return;
  paused_=paused;data_.obd_link.paused=paused;
  if(paused){
    if(active_job_>=0)failTransaction(FailureKind::kError);
    ble_.setEnabled(false);
    wifi_.setEnabled(false);
    if(model_.config.data_source==0){twai_stop();twai_clear_receive_queue();}
    data_.can_online=false;
  }else if(model_.config.data_source==0){
    twai_clear_receive_queue();
    if(twai_start()==ESP_OK)data_.can_online=true;
  }
}

int UdsClient::ecuIndex(uint32_t request_id) const {
  for(uint8_t i=0;i<VehicleData::kEcuDiagnosticCount;++i)
    if(data_.ecu_diagnostics[i].request_id==request_id)return i;
  return -1;
}

bool UdsClient::ecuReady(int index,uint32_t now) const {
  return index<0||int32_t(now-data_.ecu_diagnostics[index].backoff_until)>=0;
}

void UdsClient::noteRequest(int index){
  if(index>=0)++data_.ecu_diagnostics[index].requests;
}

void UdsClient::noteBusy(int index,uint32_t now){
  if(index<0)return;
  auto& diagnostic=data_.ecu_diagnostics[index];
  ++diagnostic.busy;
  diagnostic.busy_streak=std::min<uint8_t>(5,diagnostic.busy_streak+1);
  const uint32_t delay=500u<<(diagnostic.busy_streak-1); // 0.5, 1, 2, 4, 8 s.
  diagnostic.backoff_until=now+std::min<uint32_t>(8000,delay);
}

void UdsClient::receiveFrames() {
  twai_message_t message;
  while (twai_receive(&message, 0) == ESP_OK) {
    frame_bits_window_ += kApproxClassicCanFrameBits;
    handleFrame(message);
  }
}

bool UdsClient::startSpecial(){
  if(model_.request_palette){model_.request_palette=false;if(!data_.palette_busy){data_.palette_busy=true;palette_stage_=1;palette_count_staging_=0;palette_extension_retries_=0;palette_extension_unsupported_=false;memset(palette_staging_,0,sizeof(palette_staging_));}}
  if(model_.request_dtc){model_.request_dtc=false;if(!data_.dtc_busy){data_.dtc_busy=true;dtc_stage_=1;data_.dtc_count=data_.dtc_completed=data_.dtc_failed=0;data_.dtc_truncated=false;}}
  if(!palette_stage_&&!dtc_stage_)return false;
  const uint32_t now=millis();
  const uint32_t request_id=palette_stage_?0x70E:0x7E0;
  const int ecu=ecuIndex(request_id);
  // Keep the bus free of ordinary polling while the palette waits to retry.
  if(!ecuReady(ecu,now))return palette_stage_!=0;
  active_job_=100;active_ecu_=ecu;expected_length_=received_length_=0;next_sequence_=1;last_request_=started_at_=now;
  deadline_at_=started_at_+(model_.config.data_source==1?kBleResponseTimeoutMs:model_.config.data_source==2?kWifiResponseTimeoutMs:kResponseTimeoutMs);
  bool sent;
  if(palette_stage_){special_=1;service_=0x22;active_did_=palette_stage_==1?0x0A28:0x0586;active_request_id_=0x70E;active_response_id_=0x778;PollJob job={active_request_id_,active_response_id_,active_did_,0,0,0,0,0};sent=sendReadDid(job);}
  else{special_=2;const uint8_t modes[]={3,7,10};service_=modes[dtc_stage_-1];active_request_id_=0x7E0;active_response_id_=0x7E8;const uint8_t frame[8]={1,service_,0,0,0,0,0,0};sent=sendFrame(active_request_id_,frame);}
  if(sent){++data_.uds_requests;noteRequest(active_ecu_);}else failTransaction(FailureKind::kError);return true;
}
void UdsClient::handleFrame(const twai_message_t& message){
  if(model_.config.data_source==0&&lamp_.handle(message))return;
  if(!message.extd&&!message.rtr&&message.identifier==0x7E8&&message.data_length_code>=6&&message.data[0]==5&&message.data[1]==0x62){
    const uint16_t returned_did=readU16(message.data+2);
    if(Serial&&(returned_did==0x11F0||returned_did==0x1509))Serial.printf("BOOST_RX did=%04X raw=%04X active=%u expected=%04X\n",returned_did,readU16(message.data+4),active_job_>=0,active_did_);
  }
  if(active_job_<0||message.extd||message.rtr||message.identifier!=active_response_id_)return;
  const uint8_t dlc=message.data_length_code;if(dlc<2||dlc>8){++data_.invalid_data;failTransaction();return;}
  const uint8_t pci=message.data[0]>>4;
  if(pci==0){const uint8_t n=message.data[0]&15;if(n==0||n>7||n+1>dlc){++data_.invalid_data;failTransaction();return;}processPayload(message.data+1,n);return;}
  if(pci==1){const uint16_t n=((message.data[0]&15)<<8)|message.data[1];if(dlc!=8||n<=7||n>sizeof(payload_)){++data_.invalid_data;failTransaction();return;}expected_length_=n;received_length_=6;next_sequence_=1;memcpy(payload_,message.data+2,6);if(model_.config.data_source==0){const uint8_t flow[8]={0x30,0,0,0,0,0,0,0};if(!sendFrame(active_request_id_,flow)){failTransaction();return;}}deadline_at_=millis()+(model_.config.data_source==1?kBleResponseTimeoutMs:model_.config.data_source==2?kWifiResponseTimeoutMs:kResponseTimeoutMs);return;}
  if(pci==2){if(!expected_length_||(message.data[0]&15)!=next_sequence_){++data_.invalid_data;failTransaction();return;}const uint16_t n=std::min(uint16_t(7),uint16_t(expected_length_-received_length_));if(dlc<n+1){++data_.invalid_data;failTransaction();return;}memcpy(payload_+received_length_,message.data+1,n);received_length_+=n;next_sequence_=(next_sequence_+1)&15;deadline_at_=millis()+(model_.config.data_source==1?kBleResponseTimeoutMs:model_.config.data_source==2?kWifiResponseTimeoutMs:kResponseTimeoutMs);if(received_length_==expected_length_)processPayload(payload_,received_length_);return;}
  ++data_.invalid_data;failTransaction();
}
void UdsClient::processPayload(const uint8_t* bytes,size_t n){
  if(service_==0x22&&(active_did_==0x11F0||active_did_==0x1509)&&n>=3&&bytes[0]==0x7F&&bytes[1]==0x22){
    auto& diagnostic=data_.pressure_diagnostics[active_did_==0x11F0?0:1];diagnostic.last_nrc=bytes[2];
    if(bytes[2]==0x78)++diagnostic.pending;
    if(Serial)Serial.printf("BOOST_NRC did=%04X nrc=%02X elapsed_ms=%lu\n",active_did_,bytes[2],(unsigned long)(millis()-diagnostic.requested_at));
  }
  if(n>=3&&bytes[0]==0x7F&&bytes[1]==service_){
    if(special_==1&&palette_stage_==2&&bytes[2]==0x31)palette_extension_unsupported_=true;
    if(bytes[2]==0x78){++data_.nrc_pending;if(active_ecu_>=0)++data_.ecu_diagnostics[active_ecu_].pending;deadline_at_=millis()+kPendingTimeoutMs;return;}
    if(bytes[2]==0x21){++data_.nrc_busy;noteBusy(active_ecu_,millis());++data_.uds_error;failTransaction(FailureKind::kBusy);return;}
    ++data_.uds_error;failTransaction(FailureKind::kError);return;
  }
  if(service_==0x22){if(n<3||bytes[0]!=0x62||readU16(bytes+1)!=active_did_){++data_.invalid_data;failTransaction();return;}
    if(special_==1){size_t size=palette_stage_==1?30:60;if(n!=size+3){++data_.invalid_data;failTransaction();return;}bool any=false;for(size_t i=3;i<n;++i)any|=bytes[i]!=0;
      if(any)for(size_t i=0;i<size/3;++i){const auto* rgb=bytes+3+i*3;palette_staging_[(palette_stage_==1?0:10)+i]=((rgb[0]&0xF8)<<8)|((rgb[1]&0xFC)<<3)|(rgb[2]>>3);}
      if(palette_stage_==1){if(!any){failTransaction();return;}palette_count_staging_=10;}else if(any)palette_count_staging_=30;
    }else decode(active_did_,bytes+3,n-3);
  }else{
    if(n<2||bytes[0]!=(service_|0x40)||2+size_t(bytes[1])*2>n){++data_.invalid_data;failTransaction();return;}
    for(size_t i=0;i<bytes[1];++i){uint16_t code=readU16(bytes+2+i*2);if(!code)continue;if(data_.dtc_count>=64){data_.dtc_truncated=true;break;}data_.dtcs[data_.dtc_count++]={code,service_,0};}
  }
  finishTransaction();
}
void UdsClient::finishTransaction(){
  ++data_.uds_ok;
  if(active_ecu_>=0){auto& diagnostic=data_.ecu_diagnostics[active_ecu_];++diagnostic.successes;diagnostic.busy_streak=0;diagnostic.backoff_until=0;}
  if(special_==1){if(palette_stage_==1)palette_stage_=2;else{palette_stage_=0;data_.palette_busy=false;data_.palette_count=palette_count_staging_;memcpy(data_.palette,palette_staging_,sizeof(data_.palette));data_.palette_changed=true;model_.notice="车辆色板读取完成";}}
  if(special_==2){++data_.dtc_completed;if(++dtc_stage_>3){dtc_stage_=0;data_.dtc_busy=false;model_.notice="故障码读取结束";}}
  active_job_=-1;active_ecu_=-1;special_=0;expected_length_=received_length_=0;
}

void UdsClient::receiveWirelessFrames(){
  ObdCanFrame frame;
  while((model_.config.data_source==1?ble_.popFrame(frame):wifi_.popFrame(frame))){
    twai_message_t message={};message.identifier=frame.id;message.data_length_code=frame.length;
    memcpy(message.data,frame.data,frame.length);frame_bits_window_+=kApproxClassicCanFrameBits;handleFrame(message);
  }
}
void UdsClient::failTransaction(FailureKind kind){
  if(service_==0x22&&(active_did_==0x11F0||active_did_==0x1509)){
    auto& diagnostic=data_.pressure_diagnostics[active_did_==0x11F0?0:1];if(kind==FailureKind::kTimeout)++diagnostic.timeouts;
    if(Serial)Serial.printf("BOOST_FAIL did=%04X nrc=%02X elapsed_ms=%lu\n",active_did_,diagnostic.last_nrc,(unsigned long)(millis()-diagnostic.requested_at));
  }
  if(kind==FailureKind::kTimeout){
    ++data_.uds_timeout;
    if(active_ecu_>=0){auto& diagnostic=data_.ecu_diagnostics[active_ecu_];++diagnostic.timeouts;diagnostic.backoff_until=millis()+1000;}
  }
  // Busy is a retryable ECU condition: keep the current special stage and
  // retry it once that ECU's exponential backoff expires.
  if(kind!=FailureKind::kBusy){
    if(special_==1){
      if(palette_stage_==2&&!palette_extension_unsupported_&&palette_extension_retries_<2){
        ++palette_extension_retries_;
        if(active_ecu_>=0)data_.ecu_diagnostics[active_ecu_].backoff_until=millis()+1000;
        model_.notice="扩展色板读取重试";
      }else{
        if(palette_stage_==2&&palette_extension_unsupported_){
          memcpy(data_.palette,palette_staging_,sizeof(data_.palette));data_.palette_count=10;data_.palette_changed=true;
          model_.notice="10色已读取，扩展DID不支持";
        }else model_.notice="色板读取失败，保留原色板";
        palette_stage_=0;data_.palette_busy=false;
      }
    }
    if(special_==2){++data_.dtc_failed;if(++dtc_stage_>3){dtc_stage_=0;data_.dtc_busy=false;model_.notice="故障码读取结束，含失败项";}}
  }
  active_job_=-1;active_ecu_=-1;special_=0;expected_length_=received_length_=0;
}

void UdsClient::decode(uint16_t did, const uint8_t* bytes, size_t length) {
  const uint32_t now = millis();
  if(did==0x11F0||did==0x1509){
    auto& diagnostic=data_.pressure_diagnostics[did==0x11F0?0:1];
    if(length<2){++data_.invalid_data;return;}
    ++diagnostic.responses;diagnostic.raw=readU16(bytes);diagnostic.latency_ms=now-diagnostic.requested_at;
  }
  if(did==0x1010&&length>=2)data_.torque_nm.set(readU16(bytes)/10.0f,now);
  else if (did == 0xF405 && length >= 1) data_.coolant_c.set(bytes[0] - 40.0f, now);
  else if (did == 0x11BD && length >= 2) data_.oil_c.set(readU16(bytes) * 0.1f - 273.15f, now);
  else if (did == 0x101C && length >= 2) data_.generator_load_pct.set(readU16(bytes) / 100.0f, now);
  else if (did == 0x22D1 && length >= 2) data_.rpm.set(readU16(bytes) / 4.0f, now);
  else if (did == 0x22D2 && length >= 2) data_.speed_kph.set(readU16(bytes), now);
  else if (did == 0x2A07 && length >= 2) data_.battery_v.set(readU16(bytes) / 1000.0f + 4.0f, now);
  else if (did == 0x2A09 && length >= 4) data_.battery_a.set(readI32(bytes) / 1000.0f, now);
  else if (did == 0x2A0A && length >= 1) data_.battery_temp_c.set(bytes[0] - 40.0f, now);
  else if (did == 0x11F0 && length >= 2) {
    data_.boost_bar_abs.set(readU16(bytes) / 12800.0f, now);
    updateGaugeBoost(now);
  } else if (did == 0x1509 && length >= 2) {
    data_.ambient_pressure_bar_abs.set(readU16(bytes) / 25600.0f, now);
    updateGaugeBoost(now);
  }
  else if (did == 0xF40F && length >= 1) data_.intake_temp_c.set(bytes[0] - 40.0f, now);
  else if (did == 0xF449 && length >= 1) {
    data_.pedal_position_pct.set(bytes[0] * (100.0f / 255.0f), now);
    data_.pedal_travel_pct.set(constrain((int(bytes[0])-36) * (100.0f/180.0f),0.0f,100.0f),now);
  }
  else if (did == 0xF44A && length >= 1) data_.pedal_position2_pct.set(bytes[0] * (100.0f / 255.0f), now);
  else if (did == 0x1816 && length >= 3) {
    data_.brake_light_on=(bytes[0]&1)!=0;
    data_.brake_light_updated_at=now;
    data_.brake_pressure_bar.set(readI16(bytes+1)/100.0f,now);
  }
  else if(did==0x199D&&length>=70){
    // RDID 199D is 35 zero-based channels of big-endian current in mA.
    auto current=[&](uint8_t channel){return readU16(bytes+size_t(channel)*2);};
    for(uint8_t channel=0;channel<35;++channel)data_.lamp_current.channels_ma[channel]=current(channel);
    // 2026-10-17 capture: selected channels 12/13 match 304/320 and 544/560.
    data_.lamp_current.lnl_ma=current(12);
    data_.lamp_current.rnl_ma=current(13);
    data_.lamp_current.lb_ma=current(20);
    data_.lamp_current.mb_ma=current(22);
    data_.lamp_current.rb_ma=current(21);
    data_.lamp_current.updated_at=now;
    data_.lamp_current.valid=true;
  }
  else if(did==0x1F07&&length>=8){
    // Byte 0 packs MFL trigger position and the rolling counter. Byte 6 uses
    // independent bits for Tiptronic down (left) and up (right).
    auto& paddle=data_.paddle;
    paddle.counter=bytes[0]&0x0F;
    paddle.mfl_trigger=(bytes[0]>>4)&0x0F;
    paddle.brand=bytes[4]&0x0F;
    paddle.model=(bytes[4]>>4)&0x0F;
    paddle.raw=bytes[6];
    paddle.down=(bytes[6]&0x01)!=0;
    paddle.up=(bytes[6]&0x02)!=0;
    paddle.updated_at=now;
    paddle.valid=true;
  }
  else if (did == 0x02C1 && length >= 1) {
    data_.switch_illumination_raw=bytes[0];
    data_.switch_illumination_valid=true;
    data_.switch_illumination_updated_at=now;
  }
  else if (did == 0x02C2 && length >= 1) {
    data_.brightness_raw = bytes[0];
    data_.brightness_pct.set(bytes[0] * 0.395f, now);
  }
  else if (did == 0x1953 && length >= 6) {
    float humidity=0,windshield=0;
    // Status/sentinel bytes in this DID are not fully decoded.  Never expose
    // an impossible result such as 124 %RH as a physical measurement.
    if(decodeCabinHumidity(bytes[5],humidity))data_.humidity_pct.set(humidity,now);
    else {data_.humidity_pct.valid=false;++data_.invalid_data;}
    if(decodeWindshieldTemperature(bytes[3],windshield))data_.windshield_temp_c.set(windshield,now);
    else {data_.windshield_temp_c.valid=false;++data_.invalid_data;}
  } else if (did >= 0x18A0 && did <= 0x18A3 && length >= 10) {
    const uint8_t position = bytes[4];
    const int index = position == 0 ? 0 : position == 1 ? 1 : position == 2 ? 2 : position == 3 ? 3 : -1;
    if (index >= 0) {
      TireData& tire = data_.tires[index];
      tire.sensor_id = (static_cast<uint32_t>(bytes[0]) << 24) |
                       (static_cast<uint32_t>(bytes[1]) << 16) |
                       (static_cast<uint32_t>(bytes[2]) << 8) | bytes[3];
      tire.brand = bytes[5];
      tire.source_did = did;
      tire.pressure_bar.set(bytes[6] / 10.0f, now);
      // User-observed startup placeholder: decoded 127 C (raw 167).
      // Invalidate at the source so all temperature consumers show missing data;
      // the next ordinary response restores freshness without affecting pressure.
      if(bytes[7]==167)tire.temperature_c.valid=false;
      else tire.temperature_c.set(bytes[7] - 40.0f, now);
      tire.present = true;
    }
  } else if (did == 0x16AB && length >= 1) {
    data_.selected_gear = bytes[0];
  } else if (did == 0x14CB && length >= 1) {
    data_.engaged_gear = static_cast<int8_t>(bytes[0]);
    if(!data_.clutch_pressed)data_.waiting_for_gear=false;
    data_.gear_updated_at = now;
  } else if (did == 0x16D5 && length >= 1) {
    const bool pressed=(bytes[0]&1)!=0;
    if(pressed||data_.clutch_pressed){
      if(pressed&&!data_.clutch_pressed)gear_accelerate_=true;
      gear_fast_at_=now;gear_fast_valid_=true;
    }
    if(data_.clutch_pressed&&!pressed)data_.waiting_for_gear=true;
    data_.clutch_pressed=pressed;data_.clutch_updated_at=now;
  } else if (did == 0x2431 && length >= 3) {
    data_.gps_receiving = bytes[0] != 0;
    data_.satellites_visible = bytes[1];
    data_.satellites_tracked = bytes[2];
    data_.gps_updated_at = now;
  } else if (did == 0x2430 && length > 0) {
    String all;
    for (size_t i = 0; i < length; ++i) {
      if (bytes[i] != 0) all += static_cast<char>(bytes[i]);
      else all += '\n';
    }
    const int split = all.indexOf('\n');
    data_.longitude = split >= 0 ? all.substring(0, split) : all;
    int latitude_start = split + 1;
    while (latitude_start > 0 && latitude_start < all.length() &&
           all[latitude_start] == '\n') {
      ++latitude_start;
    }
    const int next = latitude_start > 0 ? all.indexOf('\n', latitude_start) : -1;
    data_.latitude =
        latitude_start > 0
            ? all.substring(latitude_start,
                            next >= 0 ? next : static_cast<int>(all.length()))
            : "";
    data_.gps_updated_at = now;
  } else if (did == 0x2216 && length >= 3) {
    data_.hour = bytes[0]; data_.minute = bytes[1]; data_.second = bytes[2]; data_.clock_sync_at = now;
  } else if (did == 0x2217 && length >= 4) {
    data_.year = readU16(bytes); data_.month = bytes[2]; data_.day = bytes[3]; data_.date_sync_at = now;
  }
}

void UdsClient::updateGaugeBoost(uint32_t now) {
  if (!data_.boost_bar_abs.fresh(now) ||
      !data_.ambient_pressure_bar_abs.fresh(now, kAmbientPressureFreshMs)) {
    return;
  }
  data_.boost_bar_gauge.set(
      data_.boost_bar_abs.value - data_.ambient_pressure_bar_abs.value, data_.boost_bar_abs.updated_at);
}

void UdsClient::updateBusLoad(uint32_t now) {
  const uint32_t elapsed = now - load_window_at_;
  if (elapsed < 1000) return;
  data_.diag_load_pct =
      100.0f * frame_bits_window_ / (kCanBitrate * (elapsed / 1000.0f));
  frame_bits_window_ = 0;
  load_window_at_ = now;
  data_.load_updated_at=now;
}
