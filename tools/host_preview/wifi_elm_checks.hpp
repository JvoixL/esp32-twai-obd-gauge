#pragma once

#define private public
#include "wifi_elm327.hpp"
#undef private

inline void checkWifiElmProtocol(){
  VehicleData data;WifiElm327 link(data);ObdCanFrame frame;
  const uint8_t request[8]={0x03,0x22,0x18,0xa0,0x55,0x55,0x55,0x55};
  link.phase_=WifiElm327::Phase::kReady;
  assert(link.sendCanFrame(0x70b,0x775,request,8)&&link.setup_step_==0);
  link.commandComplete();assert(link.current_header_==0x70b&&link.setup_step_==1);
  link.commandComplete();assert(link.current_filter_==0x775&&link.setup_step_==2);
  link.commandComplete();assert(link.current_flow_header_==0x70b&&link.setup_step_==3);
  link.commandComplete();assert(link.phase_==WifiElm327::Phase::kReady);

  const char response[]="775 10 0A 62 18 A0 01 02 03\r775 21 04 05 06 07 00 00 00\r";
  memcpy(link.rx_,response,sizeof(response)-1);link.rx_length_=sizeof(response)-1;link.parseResponse();
  assert(link.popFrame(frame)&&frame.id==0x775&&frame.data[0]==0x10);
  assert(link.popFrame(frame)&&frame.id==0x775&&frame.data[0]==0x21);
  assert(!link.popFrame(frame)&&data.obd_link.first_frames==1&&data.obd_link.consecutive_frames==1);

  const char error[]="NO DATA\r";memcpy(link.rx_,error,sizeof(error)-1);link.rx_length_=sizeof(error)-1;link.parseResponse();
  assert(link.takeCommandError()&&!link.takeCommandError());
  printf("Wi-Fi ELM327: flow-control routing / multi-frame / immediate NO DATA completion passed\n");
}
