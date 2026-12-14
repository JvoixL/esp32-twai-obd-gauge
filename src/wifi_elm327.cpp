#include "wifi_elm327.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace {
constexpr uint16_t kPort=35000;
constexpr uint32_t kAssociateTimeoutMs=6000;
constexpr uint32_t kCommandTimeoutMs=900;
const char* const kSsids[]={"WIFI_OBDII","WiFi_OBDII","OBDII","V-LINK","V-LINK_OBDII","OBD2","ELM327"};
const uint16_t kPorts[]={kPort,23};
int hexNibble(char c){if(c>='0'&&c<='9')return c-'0';c=char(std::toupper(uint8_t(c)));return c>='A'&&c<='F'?c-'A'+10:-1;}
bool contains(const char* text,const char* needle){return strstr(text,needle)!=nullptr;}
}

void WifiElm327::setStatus(const char* status){
  if(!strcmp(data_.obd_link.status,status))return;
  snprintf(data_.obd_link.status,sizeof(data_.obd_link.status),"%s",status);
  Serial.printf("WIFI_STATE %s\n",status);
}

void WifiElm327::setEnabled(bool enabled){
  if(enabled_==enabled)return;enabled_=enabled;
  if(enabled)start();else stop(data_.obd_link.paused?"PAUSED":"WIFI ELM OFF");
}

void WifiElm327::start(){
  if(!enabled_||phase_!=Phase::kOff||data_.wifi_online||int32_t(millis()-retry_after_)<0)return;
  data_.obd_link.ready=data_.obd_link.connected=data_.obd_link.scanning=false;
  ssid_index_=tcp_candidate_=0;init_step_=0;rx_length_=0;frame_head_=frame_tail_=0;
  snprintf(data_.obd_link.target_name,sizeof(data_.obd_link.target_name),"%s",kSsids[ssid_index_]);
  snprintf(data_.obd_link.target_address,sizeof(data_.obd_link.target_address),"192.168.0.10:35000");
  snprintf(data_.obd_link.profile,sizeof(data_.obd_link.profile),"TCP");
  Serial.printf("WIFI_TARGET %s|192.168.0.10:35000\n",kSsids[ssid_index_]);
#ifndef GAUGE_HOST_PREVIEW
  WiFi.mode(WIFI_STA);WiFi.begin(kSsids[ssid_index_]);
#endif
  phase_=Phase::kAssociating;phase_at_=millis();++data_.obd_link.connect_attempts;setStatus("WIFI ASSOCIATING");
}

void WifiElm327::stop(const char* status,bool shut_radio){
#ifndef GAUGE_HOST_PREVIEW
  client_.stop();if(shut_radio){WiFi.disconnect(true,false);WiFi.mode(WIFI_OFF);}
#else
  (void)shut_radio;
#endif
  phase_=Phase::kOff;rx_length_=0;command_at_=init_next_at_=0;command_error_=false;
  frame_head_=frame_tail_=0;current_header_=current_filter_=current_flow_header_=0;
  data_.obd_link.connected=data_.obd_link.ready=data_.obd_link.scanning=false;setStatus(status);
}

void WifiElm327::retry(const char* status){
  ++data_.obd_link.connect_failures;
  Serial.printf("WIFI_FAIL %s ok=%lu to=%lu err=%lu cmd_ms=%lu frames=%lu\n",status,
    (unsigned long)data_.uds_ok,(unsigned long)data_.uds_timeout,
    (unsigned long)data_.obd_link.elm_errors,(unsigned long)data_.obd_link.last_command_ms,
    (unsigned long)data_.obd_link.can_frames);
  stop(status);retry_after_=millis()+5000;
}

bool WifiElm327::writeCommand(const char* command){
#ifndef GAUGE_HOST_PREVIEW
  if(!client_.connected())return false;char text[40];snprintf(text,sizeof(text),"%s\r",command);
  command_at_=millis();rx_length_=0;return client_.write(reinterpret_cast<const uint8_t*>(text),strlen(text))==strlen(text);
#else
  (void)command;command_at_=millis();rx_length_=0;return true;
#endif
}

bool WifiElm327::connectNextEndpoint(){
#ifndef GAUGE_HOST_PREVIEW
  const IPAddress gateway=WiFi.gatewayIP();
  const IPAddress fixed(192,168,0,10),legacy(192,168,0,1);
  const IPAddress hosts[]={gateway,fixed,legacy};
  while(tcp_candidate_<sizeof(hosts)/sizeof(hosts[0])*sizeof(kPorts)/sizeof(kPorts[0])){
    const uint8_t candidate=tcp_candidate_++;
    const IPAddress host=hosts[candidate/(sizeof(kPorts)/sizeof(kPorts[0]))];
    const uint16_t port=kPorts[candidate%(sizeof(kPorts)/sizeof(kPorts[0]))];
    if(uint32_t(host)==0)continue;
    bool duplicate=false;
    for(uint8_t i=0;i<candidate/(sizeof(kPorts)/sizeof(kPorts[0]));++i)if(host==hosts[i])duplicate=true;
    if(duplicate)continue;
    char target[32];snprintf(target,sizeof(target),"%s:%u",host.toString().c_str(),port);
    snprintf(data_.obd_link.target_address,sizeof(data_.obd_link.target_address),"%s",target);
    Serial.printf("WIFI_TCP_TRY %s\n",target);const uint32_t started=millis();
    if(!client_.connect(host,port,250))return false;
    client_.setNoDelay(true);data_.obd_link.connected=true;
    data_.obd_link.last_connect_ms=millis()-started;
    data_.obd_link.max_connect_ms=std::max(data_.obd_link.max_connect_ms,data_.obd_link.last_connect_ms);
    Serial.printf("WIFI_TCP_OK ssid=%s target=%s ms=%lu\n",kSsids[ssid_index_],target,(unsigned long)data_.obd_link.last_connect_ms);
    return true;
  }
#endif
  return false;
}

void WifiElm327::sendNextInit(){
  static const char* commands[]={"ATZ","ATE0","ATL0","ATS1","ATH1","ATCAF0","ATCFC1","ATAL","ATSP6","ATFCSH7E0","ATFCSD300000","ATFCSM1"};
  if(init_step_>=sizeof(commands)/sizeof(commands[0])){phase_=Phase::kReady;data_.obd_link.ready=true;setStatus("WIFI ELM READY");return;}
  if(!writeCommand(commands[init_step_++]))retry("WIFI ELM TX FAIL");
}

bool WifiElm327::sendCanFrame(uint32_t request_id,uint32_t response_id,const uint8_t* bytes,uint8_t length){
  if(phase_!=Phase::kReady||!bytes||!length||length>8)return false;
  command_error_=false;pending_header_=request_id;pending_filter_=response_id;request_length_=length;memcpy(pending_request_,bytes,length);
  setup_step_=current_header_!=pending_header_?0:current_filter_!=pending_filter_?1:current_flow_header_!=pending_header_?2:3;
  phase_=Phase::kCommand;sendPendingStep();return true;
}

void WifiElm327::sendPendingStep(){
  char command[40];
  if(setup_step_==0)snprintf(command,sizeof(command),"ATSH%03lX",(unsigned long)pending_header_);
  else if(setup_step_==1)snprintf(command,sizeof(command),"ATCRA%03lX",(unsigned long)pending_filter_);
  else if(setup_step_==2)snprintf(command,sizeof(command),"ATFCSH%03lX",(unsigned long)pending_header_);
  else {size_t at=0;for(uint8_t i=0;i<request_length_&&at+2<sizeof(command);++i)at+=snprintf(command+at,sizeof(command)-at,"%02X",pending_request_[i]);}
  if(!writeCommand(command)){command_error_=true;phase_=Phase::kReady;setStatus("WIFI ELM TX FAIL");}
}

void WifiElm327::processIncoming(){
#ifndef GAUGE_HOST_PREVIEW
  while(client_.available()){
    const int byte=client_.read();if(byte<0)break;const char c=char(byte);if(!c)continue;
    data_.obd_link.last_rx_at=millis();++data_.obd_link.notifications;
    if(c=='>'){
      if(command_at_){const uint32_t elapsed=millis()-command_at_;data_.obd_link.last_command_ms=elapsed;data_.obd_link.max_command_ms=std::max(data_.obd_link.max_command_ms,elapsed);}
      parseResponse();commandComplete();continue;
    }
    if(rx_length_+1<sizeof(rx_))rx_[rx_length_++]=c;
  }
#endif
}

void WifiElm327::parseResponse(){rx_[rx_length_]=0;char* save=nullptr;for(char* line=strtok_r(rx_,"\r\n",&save);line;line=strtok_r(nullptr,"\r\n",&save))parseLine(line);rx_length_=0;}

void WifiElm327::parseLine(char* line){
  while(*line&&std::isspace(uint8_t(*line)))++line;if(!*line)return;
  char text[96]={};size_t n=0;for(;line[n]&&n+1<sizeof(text);++n)text[n]=char(std::toupper(uint8_t(line[n])));while(n&&std::isspace(uint8_t(text[n-1])))text[--n]=0;
  if(!strcmp(text,"OK")||!strncmp(text,"AT",2)||contains(text,"ELM327")||contains(text,"V-LINK")||contains(text,"SEARCHING"))return;
  if(contains(text,"NO DATA")||contains(text,"STOPPED")||contains(text,"ERROR")||!strcmp(text,"?")){command_error_=true;++data_.obd_link.elm_errors;Serial.printf("WIFI_ELM_ERROR %s\n",text);setStatus("WIFI ELM RESPONSE ERROR");return;}
  unsigned long id=0;if(sscanf(line,"%4lx",&id)!=1||id>0x7ff)return;const char* p=line;while(*p&&!std::isspace(uint8_t(*p)))++p;
  uint8_t bytes[9]={};uint8_t count=0;
  while(*p&&count<9){while(*p&&std::isspace(uint8_t(*p)))++p;if(!*p)break;const int hi=hexNibble(*p++);if(hi<0||!*p)break;const int lo=hexNibble(*p++);if(lo<0)break;bytes[count++]=uint8_t((hi<<4)|lo);while(*p&&!std::isspace(uint8_t(*p)))++p;}
  if(count==9&&bytes[0]<=8){memmove(bytes,bytes+1,8);count=8;}if(count)queueFrame(uint32_t(id),bytes,std::min<uint8_t>(8,count));
}

void WifiElm327::commandComplete(){
  command_at_=0;if(phase_==Phase::kInitializing){init_next_at_=millis()+20;return;}if(phase_!=Phase::kCommand)return;
  if(setup_step_<3){if(setup_step_==0)current_header_=pending_header_;else if(setup_step_==1)current_filter_=pending_filter_;else current_flow_header_=pending_header_;++setup_step_;sendPendingStep();return;}
  phase_=Phase::kReady;setStatus("WIFI ELM READY");
}

bool WifiElm327::queueFrame(uint32_t id,const uint8_t* bytes,uint8_t length){
  const uint8_t next=uint8_t((frame_head_+1)%16);if(next==frame_tail_)return false;++data_.obd_link.can_frames;
  if(length){const uint8_t pci=bytes[0]>>4;if(pci==0)++data_.obd_link.single_frames;else if(pci==1)++data_.obd_link.first_frames;else if(pci==2)++data_.obd_link.consecutive_frames;}
  frames_[frame_head_].id=id;frames_[frame_head_].length=length;memcpy(frames_[frame_head_].data,bytes,length);frame_head_=next;return true;
}

bool WifiElm327::popFrame(ObdCanFrame& frame){if(frame_tail_==frame_head_)return false;frame=frames_[frame_tail_];frame_tail_=uint8_t((frame_tail_+1)%16);return true;}

void WifiElm327::update(){
  if(!enabled_)return;if(data_.wifi_online){if(phase_!=Phase::kOff)stop("WIFI ELM PAUSED");return;}
#ifndef GAUGE_HOST_PREVIEW
  if(phase_==Phase::kOff){start();return;}
  if(phase_==Phase::kAssociating){
    if(WiFi.status()==WL_CONNECTED){
      tcp_candidate_=0;phase_=Phase::kConnecting;phase_at_=millis();
      Serial.printf("WIFI_ASSOC ssid=%s local=%s gateway=%s rssi=%d\n",kSsids[ssid_index_],WiFi.localIP().toString().c_str(),WiFi.gatewayIP().toString().c_str(),WiFi.RSSI());
      setStatus("WIFI ELM TCP");
    }
    else if(millis()-phase_at_>=kAssociateTimeoutMs){
      WiFi.disconnect(true,false);
      if(++ssid_index_<sizeof(kSsids)/sizeof(kSsids[0])){snprintf(data_.obd_link.target_name,sizeof(data_.obd_link.target_name),"%s",kSsids[ssid_index_]);Serial.printf("WIFI_AP_TRY ssid=%s\n",kSsids[ssid_index_]);WiFi.mode(WIFI_STA);WiFi.begin(kSsids[ssid_index_]);phase_at_=millis();}
      else retry("WIFI ELM AP NOT FOUND");
    }return;
  }
  if(phase_==Phase::kConnecting){
    if(millis()-phase_at_<300)return;phase_at_=millis();
    if(connectNextEndpoint()){phase_=Phase::kInitializing;init_step_=0;init_next_at_=millis();setStatus("WIFI ELM INIT");}
    else if(tcp_candidate_>=6)retry("WIFI ELM TCP FAIL");
    return;
  }
  if(!client_.connected()){retry("WIFI ELM DISCONNECTED");return;}processIncoming();
  if(phase_==Phase::kInitializing&&millis()>=init_next_at_&&!command_at_)sendNextInit();
  if(command_at_&&millis()-command_at_>kCommandTimeoutMs){command_error_=true;++data_.obd_link.elm_errors;retry("WIFI ELM TIMEOUT");}
#else
  if(phase_==Phase::kOff)start();
#endif
}
