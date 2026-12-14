#pragma once

#define private public
#include "ble_elm327.hpp"
#undef private

inline void checkBleElmProtocol(){
  VehicleData data;BleElm327 link(data);
  const uint8_t request[8]={0x03,0x22,0x18,0xa0,0x55,0x55,0x55,0x55};
  link.phase_=BleElm327::Phase::kReady;
  assert(link.sendCanFrame(0x70b,0x775,request,8));
  assert(link.setup_step_==0);
  link.commandComplete();assert(link.current_header_==0x70b&&link.setup_step_==1);
  link.commandComplete();assert(link.current_filter_==0x775&&link.setup_step_==2);
  link.commandComplete();assert(link.current_flow_header_==0x70b&&link.setup_step_==3);
  link.commandComplete();assert(link.phase_==BleElm327::Phase::kReady);

  link.phase_=BleElm327::Phase::kCommand;link.setup_step_=3;
  const char single[]="7E8 05 62 11 F0 32 00 00 00\r>";
  link.onBytes(reinterpret_cast<const uint8_t*>(single),sizeof(single)-1);
  link.processIncoming();
  ObdCanFrame frame;assert(link.popFrame(frame));assert(frame.id==0x7e8&&frame.length==8);
  assert(frame.data[0]==0x05&&frame.data[1]==0x62&&frame.data[2]==0x11&&frame.data[3]==0xf0);
  link.phase_=BleElm327::Phase::kCommand;link.setup_step_=3;
  const char multi[]="7DD 10 0A 62 18 16 01 02 03\r7DD 21 04 05 06 07 00 00 00\r>";
  link.onBytes(reinterpret_cast<const uint8_t*>(multi),sizeof(multi)-1);
  link.processIncoming();
  assert(link.popFrame(frame)&&frame.id==0x7dd&&frame.data[0]==0x10);
  assert(link.popFrame(frame)&&frame.id==0x7dd&&frame.data[0]==0x21);
  assert(!link.popFrame(frame));
  assert(data.obd_link.can_frames==3&&data.obd_link.single_frames==1);
  assert(data.obd_link.first_frames==1&&data.obd_link.consecutive_frames==1);
  link.phase_=BleElm327::Phase::kCommand;link.setup_step_=3;link.command_error_=false;
  const char no_data[]="NO DATA\r>";
  link.onBytes(reinterpret_cast<const uint8_t*>(no_data),sizeof(no_data)-1);
  link.processIncoming();
  assert(link.takeCommandError());assert(!link.takeCommandError());
  printf("BLE ELM327: flow-control routing / frames / immediate NO DATA completion passed\n");
}
