#include "ble_elm327.hpp"
#include "ble_runtime.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#ifndef GAUGE_HOST_PREVIEW
#include <BLEDevice.h>
#include <BLEClient.h>
#include <BLEAdvertisedDevice.h>
#include <BLERemoteService.h>
#include <BLERemoteCharacteristic.h>

BleElm327* BleElm327::callback_owner_=nullptr;

void BleElm327::notifyCallback(BLERemoteCharacteristic*,uint8_t* bytes,size_t length,bool){
  if(callback_owner_)callback_owner_->onBytes(bytes,length);
}
void BleElm327::scanCompleteCallback(BLEScanResults){
  if(callback_owner_){callback_owner_->scan_complete_=true;callback_owner_->data_.obd_link.scanning=false;}
}
#endif

namespace {
#ifndef GAUGE_HOST_PREVIEW
bool nameLooksLikeObd(const std::string& source){
  String name(source.c_str());name.toUpperCase();
  name.replace(" ","");name.replace("_","");name.replace("-","");
  return name.indexOf("ANDROIDVLINK")>=0||name.indexOf("IOSVLINK")>=0||
         name.indexOf("VLINK")>=0||name.indexOf("ICARPRO")>=0||name.indexOf("VGATE")>=0;
}
#endif
int hexNibble(char c){if(c>='0'&&c<='9')return c-'0';c=char(std::toupper(uint8_t(c)));return c>='A'&&c<='F'?c-'A'+10:-1;}
bool contains(const char* text,const char* needle){return strstr(text,needle)!=nullptr;}
}

void BleElm327::setStatus(const char* status){
  if(!strcmp(data_.obd_link.status,status))return;
  snprintf(data_.obd_link.status,sizeof(data_.obd_link.status),"%s",status);Serial.printf("BLE_OBD_STATE %s\n",status);
}

void BleElm327::setEnabled(bool enabled){
  if(enabled_==enabled)return;enabled_=enabled;
  if(enabled)start();else stop(data_.obd_link.paused?"PAUSED":"BLE OFF");
}

void BleElm327::start(){
  if(!enabled_||phase_!=Phase::kOff||data_.wifi_online)return;
  if(int32_t(millis()-retry_after_)<0)return;
  if(!ble_runtime::ready()||!ble_runtime::acquireScan(ble_runtime::ScanOwner::kBleElm)){setStatus("BLE OBD WAITING");return;}
  data_.obd_link.ready=data_.obd_link.connected=false;data_.obd_link.scanning=true;setStatus("SEARCHING BLE OBD");
#ifndef GAUGE_HOST_PREVIEW
  callback_owner_=this;if(!client_)client_=BLEDevice::createClient();scan_=BLEDevice::getScan();scan_->setActiveScan(true);
  scan_complete_=false;scan_in_progress_=scan_->start(2,scanCompleteCallback,false);
  phase_=scan_in_progress_?Phase::kScanning:Phase::kOff;
  if(!scan_in_progress_){ble_runtime::releaseScan(ble_runtime::ScanOwner::kBleElm);data_.obd_link.scanning=false;setStatus("SCAN START FAILED");}
#else
  phase_=Phase::kScanning;
#endif
  last_scan_at_=scan_started_at_=millis();
}

void BleElm327::stop(const char* status){
#ifndef GAUGE_HOST_PREVIEW
  if(connect_task_running_){stop_requested_=true;data_.obd_link.scanning=data_.obd_link.connected=data_.obd_link.ready=false;setStatus(status);return;}
  if(scan_&&scan_in_progress_&&ble_runtime::scanOwner()==ble_runtime::ScanOwner::kBleElm)scan_->stop();
  if(client_&&client_->isConnected())client_->disconnect();
  callback_owner_=nullptr;notify_=write_=nullptr;
  if(target_){delete target_;target_=nullptr;}
  ble_runtime::releaseScan(ble_runtime::ScanOwner::kBleElm);
#endif
  phase_=Phase::kOff;scan_in_progress_=scan_complete_=false;rx_length_=0;command_at_=init_next_at_=0;command_error_=false;frame_head_=frame_tail_=0;
  current_header_=current_filter_=current_flow_header_=0;
#ifndef GAUGE_HOST_PREVIEW
  portENTER_CRITICAL(&notify_mux_);notify_head_=notify_tail_=0;portEXIT_CRITICAL(&notify_mux_);
#else
  notify_head_=notify_tail_=0;
#endif
  data_.obd_link.scanning=data_.obd_link.connected=data_.obd_link.ready=false;setStatus(status);
}

void BleElm327::scheduleRetry(const char* reason){
  static const uint32_t delays[]={5000,15000,30000,60000};
  const uint8_t slot=std::min<uint8_t>(retry_level_,3);
  retry_after_=millis()+delays[slot];if(retry_level_<4)++retry_level_;
  data_.obd_link.retry_level=retry_level_;
  char text[32];snprintf(text,sizeof(text),"%s RETRY %luS",reason,(unsigned long)(delays[slot]/1000));setStatus(text);
}

#ifndef GAUGE_HOST_PREVIEW
bool BleElm327::selectTarget(){
  if(!scan_)return false;BLEScanResults results=scan_->getResults();
  int selected=-1,best_rssi=-127;
  for(int i=0;i<results.getCount();++i){
    BLEAdvertisedDevice device=results.getDevice(i);
    if(device.haveName()){
      Serial.printf("BLE_SEEN name=%s address=%s rssi=%d\n",device.getName().c_str(),device.getAddress().toString().c_str(),device.getRSSI());
    }
    if(!device.haveName()||!nameLooksLikeObd(device.getName()))continue;
    if(selected<0||device.getRSSI()>best_rssi){selected=i;best_rssi=device.getRSSI();}
  }
  if(selected<0)return false;
  if(target_)delete target_;target_=new BLEAdvertisedDevice(results.getDevice(selected));
  if(!target_)return false;
  snprintf(data_.obd_link.target_name,sizeof(data_.obd_link.target_name),"%s",target_->getName().c_str());
  snprintf(data_.obd_link.target_address,sizeof(data_.obd_link.target_address),"%s",target_->getAddress().toString().c_str());
  Serial.printf("BLE_OBD_TARGET name=%s address=%s rssi=%d\n",data_.obd_link.target_name,data_.obd_link.target_address,best_rssi);
  Serial.printf("BLE_OBD_TARGET %s|%s|%d\n",data_.obd_link.target_name,data_.obd_link.target_address,best_rssi);
  return true;
}

bool BleElm327::connectTarget(){
  if(!target_||!client_)return false;
  struct Profile {const char* tag;const char* service;const char* notify;const char* write;};
  static const Profile profiles[]={
    {"18F0","18f0","2af0","2af1"},
    {"FFF0","fff0","fff1","fff2"},
    {"FFE0","ffe0","ffe1","ffe1"},
  };
  setStatus("CONNECTING BLE OBD");++data_.obd_link.connect_attempts;
  if(!client_->connect(target_))return false;
  if(stop_requested_)return false;
  setStatus("BINDING BLE OBD GATT");
  notify_=write_=nullptr;data_.obd_link.profile[0]=0;
  for(const auto& profile:profiles){
    BLERemoteService* service=client_->getService(BLEUUID(profile.service));if(!service)continue;
    auto* candidate_notify=service->getCharacteristic(BLEUUID(profile.notify));
    auto* candidate_write=service->getCharacteristic(BLEUUID(profile.write));
    if(!candidate_notify||!candidate_write||!candidate_notify->canNotify()||(!candidate_write->canWrite()&&!candidate_write->canWriteNoResponse()))continue;
    notify_=candidate_notify;write_=candidate_write;snprintf(data_.obd_link.profile,sizeof(data_.obd_link.profile),"%s",profile.tag);break;
  }
  if(!notify_||!write_)return false;
  Serial.printf("BLE_OBD_GATT profile=%s notify=%s write=%s\n",data_.obd_link.profile,notify_->getUUID().toString().c_str(),write_->getUUID().toString().c_str());
  notify_->registerForNotify(notifyCallback);delay(200);return !stop_requested_&&client_->isConnected();
}

void BleElm327::connectTaskEntry(void* owner){
  auto* self=static_cast<BleElm327*>(owner);const uint32_t started=millis();
  bool success=self->connectTarget();
  if((!success||self->stop_requested_)&&self->client_&&self->client_->isConnected())self->client_->disconnect();
  const uint32_t elapsed=millis()-started;self->data_.obd_link.last_connect_ms=elapsed;
  self->data_.obd_link.max_connect_ms=std::max(self->data_.obd_link.max_connect_ms,elapsed);
  if(!success)++self->data_.obd_link.connect_failures;
  Serial.printf("BLE_OBD_CONNECT ok=%u ms=%lu profile=%s\n",success?1:0,(unsigned long)elapsed,self->data_.obd_link.profile);
  if(self->scan_)self->scan_->clearResults();
  if(self->target_){delete self->target_;self->target_=nullptr;}
  self->connect_task_success_=success&&!self->stop_requested_;
  if(self->stop_requested_){self->phase_=Phase::kOff;self->notify_=self->write_=nullptr;self->callback_owner_=nullptr;}
  self->connect_task_done_=true;self->connect_task_running_=false;
  ble_runtime::releaseScan(ble_runtime::ScanOwner::kBleElm);vTaskDelete(nullptr);
}

bool BleElm327::startConnectTask(){
  connect_task_done_=connect_task_success_=stop_requested_=false;connect_task_running_=true;phase_=Phase::kConnecting;
  if(xTaskCreatePinnedToCore(connectTaskEntry,"ble-elm-connect",6144,this,1,nullptr,0)!=pdPASS){
    connect_task_running_=false;ble_runtime::releaseScan(ble_runtime::ScanOwner::kBleElm);return false;
  }
  return true;
}
#endif

bool BleElm327::writeCommand(const char* command){
#ifndef GAUGE_HOST_PREVIEW
  if(!write_||!client_||!client_->isConnected())return false;
  char text[40];snprintf(text,sizeof(text),"%s\r",command);
  // Some adapters require acknowledged writes on
  // 2AF1.  Timestamp before entering the BLE stack so a slow write cannot be
  // charged to the preceding command by the main-loop timeout checker.
  command_at_=millis();rx_length_=0;
  write_->writeValue(reinterpret_cast<uint8_t*>(text),strlen(text),true);
#else
  command_at_=millis();rx_length_=0;
#endif
  return true;
}

void BleElm327::sendNextInit(){
  // Mode 1 is required because this project talks to several non-standard
  // physical UDS address pairs (for example TPMS 70B -> 775).  The initial
  // 7E0 value only makes the mode valid; sendCanFrame updates FC SH to the
  // actual request CAN ID before every ECU/address change.
  static const char* commands[]={"ATZ","ATE0","ATL0","ATS1","ATH1","ATCAF0","ATCFC1","ATAL","ATSP6",
                                 "ATFCSH7E0","ATFCSD300000","ATFCSM1"};
  if(init_step_>=sizeof(commands)/sizeof(commands[0])){phase_=Phase::kReady;data_.obd_link.ready=true;retry_level_=0;retry_after_=0;data_.obd_link.retry_level=0;setStatus("BLE OBD READY");return;}
  writeCommand(commands[init_step_++]);
}

bool BleElm327::sendCanFrame(uint32_t request_id,uint32_t response_id,const uint8_t* bytes,uint8_t length){
  if(phase_!=Phase::kReady||!bytes||length==0||length>8)return false;
  command_error_=false;
  pending_header_=request_id;pending_filter_=response_id;request_length_=length;memcpy(pending_request_,bytes,length);
  setup_step_=current_header_!=pending_header_?0:
              current_filter_!=pending_filter_?1:
              current_flow_header_!=pending_header_?2:3;
  phase_=Phase::kCommand;sendPendingStep();return true;
}

void BleElm327::sendPendingStep(){
  char command[40];
  if(setup_step_==0){snprintf(command,sizeof(command),"ATSH%03lX",(unsigned long)pending_header_);writeCommand(command);return;}
  if(setup_step_==1){snprintf(command,sizeof(command),"ATCRA%03lX",(unsigned long)pending_filter_);writeCommand(command);return;}
  if(setup_step_==2){snprintf(command,sizeof(command),"ATFCSH%03lX",(unsigned long)pending_header_);writeCommand(command);return;}
  size_t at=0;for(uint8_t i=0;i<request_length_&&at+2<sizeof(command);++i)at+=snprintf(command+at,sizeof(command)-at,"%02X",pending_request_[i]);
  writeCommand(command);
}

void BleElm327::onBytes(const uint8_t* bytes,size_t length){
  if(!bytes||!length)return;++data_.obd_link.notifications;data_.obd_link.last_rx_at=millis();
#ifndef GAUGE_HOST_PREVIEW
  portENTER_CRITICAL(&notify_mux_);
#endif
  for(size_t i=0;i<length;++i){
    const uint16_t next=uint16_t((notify_head_+1)%sizeof(notify_rx_));
    if(next==notify_tail_)break;
    notify_rx_[notify_head_]=bytes[i];notify_head_=next;
  }
#ifndef GAUGE_HOST_PREVIEW
  portEXIT_CRITICAL(&notify_mux_);
#endif
}

void BleElm327::processIncoming(){
  for(;;){
    uint8_t byte=0;bool available=false;
#ifndef GAUGE_HOST_PREVIEW
    portENTER_CRITICAL(&notify_mux_);
#endif
    if(notify_tail_!=notify_head_){byte=notify_rx_[notify_tail_];notify_tail_=uint16_t((notify_tail_+1)%sizeof(notify_rx_));available=true;}
#ifndef GAUGE_HOST_PREVIEW
    portEXIT_CRITICAL(&notify_mux_);
#endif
    if(!available)break;
    const char c=char(byte);if(c==0)continue;
    if(c=='>'){
      if(command_at_){const uint32_t elapsed=millis()-command_at_;data_.obd_link.last_command_ms=elapsed;data_.obd_link.max_command_ms=std::max(data_.obd_link.max_command_ms,elapsed);}
      parseResponse();commandComplete();continue;
    }
    if(rx_length_+1<sizeof(rx_))rx_[rx_length_++]=c;
  }
}

void BleElm327::parseResponse(){
  rx_[rx_length_]=0;
  if(phase_==Phase::kInitializing){
    char diagnostic[72]={};size_t n=std::min(rx_length_,sizeof(diagnostic)-1);
    for(size_t i=0;i<n;++i)diagnostic[i]=(rx_[i]=='\r'||rx_[i]=='\n')?'|':rx_[i];
    Serial.printf("BLE_OBD_ELM %s\n",diagnostic);
  }
  char* save=nullptr;
  for(char* line=strtok_r(rx_,"\r\n",&save);line;line=strtok_r(nullptr,"\r\n",&save))parseLine(line);
  rx_length_=0;
}

void BleElm327::parseLine(char* line){
  while(*line&&std::isspace(uint8_t(*line)))++line;if(!*line)return;
  char text[96]={};size_t textLength=0;for(;line[textLength]&&textLength+1<sizeof(text);++textLength)text[textLength]=char(std::toupper(uint8_t(line[textLength])));
  while(textLength&&std::isspace(uint8_t(text[textLength-1])))text[--textLength]=0;
  if(!strcmp(text,"OK")||!strncmp(text,"AT",2)||contains(text,"ELM327")||contains(text,"VLINK")||contains(text,"SEARCHING"))return;
  if(contains(text,"NO DATA")||contains(text,"STOPPED")||contains(text,"ERROR")||!strcmp(text,"?")){
    command_error_=true;++data_.obd_link.elm_errors;
    Serial.printf("BLE_OBD_ELM_ERROR %s\n",text);setStatus("ELM RESPONSE ERROR");return;
  }
  // With headers and spaces enabled the first token is the 11-bit response ID.
  unsigned long id=0;if(sscanf(line,"%4lx",&id)!=1||id>0x7ff)return;
  const char* p=line;while(*p&&!std::isspace(uint8_t(*p)))++p;
  uint8_t bytes[9]={};uint8_t count=0;
  while(*p&&count<9){while(*p&&std::isspace(uint8_t(*p)))++p;if(!*p)break;int hi=hexNibble(*p++);if(hi<0||!*p)break;int lo=hexNibble(*p++);if(lo<0)break;bytes[count++]=uint8_t((hi<<4)|lo);while(*p&&!std::isspace(uint8_t(*p)))++p;}
  if(count==9&&bytes[0]<=8){memmove(bytes,bytes+1,8);count=8;} // Optional DLC token.
  if(count)queueFrame(uint32_t(id),bytes,std::min<uint8_t>(8,count));
}

void BleElm327::commandComplete(){
  if(phase_==Phase::kInitializing){
    command_at_=0;init_next_at_=millis()+150;return;
  }
  if(phase_!=Phase::kCommand)return;
  if(setup_step_==0){current_header_=pending_header_;setup_step_=1;sendPendingStep();return;}
  if(setup_step_==1){current_filter_=pending_filter_;setup_step_=2;sendPendingStep();return;}
  if(setup_step_==2){current_flow_header_=pending_header_;setup_step_=3;sendPendingStep();return;}
  phase_=Phase::kReady;setStatus("BLE OBD READY");
}

bool BleElm327::queueFrame(uint32_t id,const uint8_t* bytes,uint8_t length){
  const uint8_t next=uint8_t((frame_head_+1)%16);if(next==frame_tail_)return false;
  ++data_.obd_link.can_frames;
  if(length){const uint8_t pci=bytes[0]>>4;if(pci==0)++data_.obd_link.single_frames;else if(pci==1)++data_.obd_link.first_frames;else if(pci==2)++data_.obd_link.consecutive_frames;}
  frames_[frame_head_].id=id;frames_[frame_head_].length=length;memcpy(frames_[frame_head_].data,bytes,length);frame_head_=next;return true;
}
bool BleElm327::popFrame(ObdCanFrame& frame){if(frame_tail_==frame_head_)return false;frame=frames_[frame_tail_];frame_tail_=uint8_t((frame_tail_+1)%16);return true;}

void BleElm327::update(){
  if(!enabled_)return;
  if(data_.wifi_online){if(phase_!=Phase::kOff)stop("BLE PAUSED BY WIFI");return;}
  processIncoming();
  if(phase_==Phase::kOff){start();return;}
#ifndef GAUGE_HOST_PREVIEW
  if(phase_==Phase::kScanning&&!scan_complete_&&millis()-scan_started_at_>5000){
    if(scan_&&ble_runtime::scanOwner()==ble_runtime::ScanOwner::kBleElm)scan_->stop();scan_in_progress_=scan_complete_=false;
    ble_runtime::releaseScan(ble_runtime::ScanOwner::kBleElm);data_.obd_link.scanning=false;phase_=Phase::kOff;scheduleRetry("SCAN TIMEOUT");return;
  }
  if(client_&&data_.obd_link.connected&&!client_->isConnected()){stop("BLE OBD DISCONNECTED");return;}
  if(phase_==Phase::kScanning&&scan_complete_){scan_in_progress_=scan_complete_=false;data_.obd_link.scanning=false;
    if(!selectTarget()){scan_->clearResults();ble_runtime::releaseScan(ble_runtime::ScanOwner::kBleElm);phase_=Phase::kOff;scheduleRetry("NOT FOUND");return;}
    if(!startConnectTask()){phase_=Phase::kOff;scheduleRetry("TASK FAILED");}return;}
  if(phase_==Phase::kConnecting){
    if(!connect_task_done_)return;connect_task_done_=false;
    if(!connect_task_success_){phase_=Phase::kOff;notify_=write_=nullptr;scheduleRetry("CONNECT FAIL");return;}
    data_.obd_link.connected=true;++data_.obd_link.reconnects;phase_=Phase::kInitializing;init_step_=ate0_retries_=0;rx_length_=0;command_at_=0;
    setStatus("INITIALIZING ELM");init_next_at_=millis()+200;return;
  }
#endif
  if(phase_==Phase::kInitializing&&!command_at_&&int32_t(millis()-init_next_at_)>=0){sendNextInit();return;}
  if((phase_==Phase::kInitializing||phase_==Phase::kCommand)&&command_at_&&millis()-command_at_>3000){
    if(phase_==Phase::kInitializing&&init_step_==2&&ate0_retries_==0){
      ++ate0_retries_;init_step_=1;command_at_=0;rx_length_=0;init_next_at_=millis()+100;
      Serial.printf("BLE_OBD_ELM_RETRY ATE0\n");setStatus("RETRYING ATE0");return;
    }
    stop("ELM TIMEOUT");scheduleRetry("ELM TIMEOUT");
  }
}
