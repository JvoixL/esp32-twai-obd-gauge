#include "v1_ble_client.hpp"
#include "ble_runtime.hpp"

#include <algorithm>
#include <cstring>

#ifndef GAUGE_HOST_PREVIEW
#include <BLEDevice.h>
#include <esp_gattc_api.h>

namespace {
BLEUUID service_uuid("92A0AFF4-9E05-11E2-AA59-F23C91AEC05E");
BLEUUID notify_uuid("92A0B2CE-9E05-11E2-AA59-F23C91AEC05E");
BLEUUID write_uuid("92A0B6D4-9E05-11E2-AA59-F23C91AEC05E");
}

V1BleClient* V1BleClient::callback_owner_=nullptr;

void V1BleClient::notifyCallback(BLERemoteCharacteristic*,uint8_t* bytes,size_t length,bool){
  if(callback_owner_){
    auto& state=callback_owner_->data_.v1;
    ++state.notifications;state.last_notification_at=millis();
    state.last_notification_len=uint8_t(std::min(length,size_t(255)));
    memset(state.last_notification_head,0,sizeof(state.last_notification_head));
    if(bytes)memcpy(state.last_notification_head,bytes,std::min(length,sizeof(state.last_notification_head)));
    callback_owner_->decoder_.feed(bytes,length,state,state.last_notification_at);
  }
}

void V1BleClient::scanCompleteCallback(BLEScanResults){
  if(callback_owner_){callback_owner_->scan_complete_=true;callback_owner_->data_.v1.scanning=false;}
}
#endif

void V1BleClient::status(const char* text){
  if(!strcmp(data_.v1.status,text))return;
  snprintf(data_.v1.status,sizeof(data_.v1.status),"%s",text);Serial.printf("V1_STATE %s\n",text);
}

bool V1BleClient::activate(){
  if(data_.v1.active)return true;
  if(data_.wifi_online){status("CLOSE WIFI FIRST");return false;}
  if(!ble_runtime::ready()&&!ble_runtime::begin()){status("BLE INIT FAILED");return false;}
  data_.v1=VehicleData::V1State{};data_.v1.active=true;status("V1 WAITING");decoder_.reset();
#ifndef GAUGE_HOST_PREVIEW
  callback_owner_=this;if(!client_)client_=BLEDevice::createClient();scan_=BLEDevice::getScan();scan_->setActiveScan(true);
#endif
  last_scan_at_=last_request_at_=last_write_at_=0;request_retries_=0;return true;
}

void V1BleClient::deactivate(){
#ifndef GAUGE_HOST_PREVIEW
  if(connect_task_running_){stop_requested_=true;data_.v1=VehicleData::V1State{};status("V1 STOPPING");return;}
  if(scan_&&scan_in_progress_&&ble_runtime::scanOwner()==ble_runtime::ScanOwner::kV1)scan_->stop();scan_in_progress_=scan_complete_=false;if(client_&&client_->isConnected())client_->disconnect();
  ble_runtime::releaseScan(ble_runtime::ScanOwner::kV1);
  if(target_){delete target_;target_=nullptr;}
  callback_owner_=nullptr;notify_=write_=nullptr;
#endif
  data_.v1=VehicleData::V1State{};status("V1 READY");decoder_.reset();
}

bool V1BleClient::setCurrentAlertMuted(bool muted){
  if(!data_.v1.active||!data_.v1.connected||!data_.v1.alert)return false;
#ifndef GAUGE_HOST_PREVIEW
  if(!write_||!client_||!client_->isConnected())return false;
  uint8_t request[8];const size_t n=V1ProtocolDecoder::mutePacket(muted,request,sizeof(request));
  if(!n||!writePacket(request,n))return false;
#endif
  data_.v1.muted=muted;
  if(muted){++data_.v1.mute_requests;data_.v1.last_mute_at=millis();status("V1 MUTE SENT");}
  else {++data_.v1.unmute_requests;status("V1 UNMUTE SENT");}
  return true;
}
bool V1BleClient::muteCurrentAlert(){return setCurrentAlertMuted(true);}
bool V1BleClient::unmuteCurrentAlert(){return setCurrentAlertMuted(false);}

#ifndef GAUGE_HOST_PREVIEW
bool V1BleClient::writePacket(const uint8_t* bytes,size_t size){
  if(!write_||!client_||!client_->isConnected()||!size)return false;
  const uint32_t now=millis();
  if(last_write_at_&&uint32_t(now-last_write_at_)<300)return false;
  last_write_at_=now;
  const esp_err_t result=esp_ble_gattc_write_char(client_->getGattcIf(),client_->getConnId(),
    write_->getHandle(),size,const_cast<uint8_t*>(bytes),ESP_GATT_WRITE_TYPE_NO_RSP,
    ESP_GATT_AUTH_REQ_NONE);
  if(result!=ESP_OK)return false;
  return true;
}
bool V1BleClient::selectV1(){
  if(!scan_)return false;
  BLEScanResults results=scan_->getResults();
  for(int i=0;i<results.getCount();++i){
    BLEAdvertisedDevice device=results.getDevice(i);
    if(!device.haveServiceUUID()||!device.isAdvertisingService(service_uuid))continue;
    if(target_)delete target_;target_=new BLEAdvertisedDevice(device);
    if(target_)Serial.printf("V1_TARGET %s|%s|%d\n",device.haveName()?device.getName().c_str():"(no-name)",device.getAddress().toString().c_str(),device.getRSSI());
    return target_!=nullptr;
  }
  return false;
}
bool V1BleClient::connectV1(){
  if(!target_||!client_)return false;status("CONNECTING V1");
  if(!client_->connect(target_)||stop_requested_)return false;
  BLERemoteService* service=client_->getService(service_uuid);if(!service)return false;
  notify_=service->getCharacteristic(notify_uuid);write_=service->getCharacteristic(write_uuid);
  if(!notify_||!write_||!notify_->canNotify())return false;
  notify_->registerForNotify(notifyCallback);delay(100);
  if(stop_requested_)return false;
  request_retries_=0;requestAlerts();data_.v1.connected=true;data_.v1.scanning=false;status("V1 CONNECTED");return true;
}
void V1BleClient::connectTaskEntry(void* owner){
  auto* self=static_cast<V1BleClient*>(owner);const uint32_t started=millis();const bool success=self->connectV1();
  if((!success||self->stop_requested_)&&self->client_&&self->client_->isConnected())self->client_->disconnect();
  if(!success){self->data_.v1.connected=false;self->data_.v1.scanning=false;self->notify_=self->write_=nullptr;if(!self->stop_requested_)self->status("V1 CONNECT FAILED");}
  if(self->scan_)self->scan_->clearResults();if(self->target_){delete self->target_;self->target_=nullptr;}
  if(self->stop_requested_){self->callback_owner_=nullptr;self->data_.v1=VehicleData::V1State{};self->status("V1 READY");}
  Serial.printf("V1_CONNECT ok=%u ms=%lu\n",success?1:0,(unsigned long)(millis()-started));
  self->connect_task_running_=false;ble_runtime::releaseScan(ble_runtime::ScanOwner::kV1);vTaskDelete(nullptr);
}
bool V1BleClient::startConnectTask(){
  stop_requested_=false;connect_task_running_=true;
  if(xTaskCreatePinnedToCore(connectTaskEntry,"v1-connect",6144,this,1,nullptr,0)!=pdPASS){connect_task_running_=false;ble_runtime::releaseScan(ble_runtime::ScanOwner::kV1);return false;}
  return true;
}
void V1BleClient::requestAlerts(){
  if(!write_||!client_||!client_->isConnected())return;
  uint8_t request[8];const size_t n=V1ProtocolDecoder::startAlertPacket(request,sizeof(request));
  if(writePacket(request,n)){last_request_at_=millis();++request_retries_;}
}
#endif

void V1BleClient::update(){
  if(!data_.v1.active)return;
  if(data_.wifi_online){deactivate();status("V1 PAUSED BY WIFI");return;}
#ifndef GAUGE_HOST_PREVIEW
  if(data_.v1.connected&&client_&&client_->isConnected()){
    if(!data_.v1.packets&&request_retries_<4&&millis()-last_request_at_>=3000)
      requestAlerts();
    if(!data_.v1.notifications&&request_retries_>=4)status("V1 NO DATA");
    return;
  }
  if(data_.v1.connected){data_.v1.connected=false;data_.v1.alert=false;data_.v1.muted=false;notify_=write_=nullptr;status("V1 DISCONNECTED");}
  if(connect_task_running_)return;
  const uint32_t now=millis();
  if(scan_in_progress_&&!scan_complete_&&now-last_scan_at_>5000){
    if(scan_&&ble_runtime::scanOwner()==ble_runtime::ScanOwner::kV1)scan_->stop();scan_in_progress_=scan_complete_=false;
    ble_runtime::releaseScan(ble_runtime::ScanOwner::kV1);data_.v1.scanning=false;status("V1 SCAN TIMEOUT");return;
  }
  if(scan_in_progress_){if(!scan_complete_)return;scan_in_progress_=false;scan_complete_=false;
    if(!selectV1()){scan_->clearResults();ble_runtime::releaseScan(ble_runtime::ScanOwner::kV1);data_.v1.scanning=false;status("V1 NOT FOUND");return;}
    if(!startConnectTask())status("V1 TASK FAILED");return;}
  if(!last_scan_at_||now-last_scan_at_>=5000){
    if(!ble_runtime::acquireScan(ble_runtime::ScanOwner::kV1)){status("V1 WAITING");return;}
    last_scan_at_=now;data_.v1.scanning=true;status("SEARCHING V1");scan_complete_=false;
    scan_in_progress_=scan_->start(2,scanCompleteCallback,false);
    if(!scan_in_progress_){ble_runtime::releaseScan(ble_runtime::ScanOwner::kV1);data_.v1.scanning=false;status("SCAN START FAILED");}
  }
#endif
}
