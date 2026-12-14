#pragma once

#include "lamp_test.hpp"

inline twai_message_t lampFrame(std::initializer_list<uint8_t> bytes){
  twai_message_t frame={};frame.identifier=0x778;frame.data_length_code=bytes.size();
  size_t i=0;for(uint8_t byte:bytes)frame.data[i++]=byte;return frame;
}

inline void checkLampTest(){
  const uint8_t session_request[]={0x02,0x10,0x03,0x55,0x55,0x55,0x55,0x55};
  auto session_ack=lampFrame({0x06,0x50,0x03,0x00,0x32,0x01,0xF4,0xAA});
  auto flow=lampFrame({0x30,0x0F,0x05,0xAA,0xAA,0xAA,0xAA,0xAA});
  auto response_cf=lampFrame({0x21,0x00,0x00,0xAA,0xAA,0xAA,0xAA,0xAA});

  VehicleData data;LampTest lamp(data);preview_now=600000;twai_tx_count=0;
  assert(data.lamp_timing[0].on_ms==63&&data.lamp_timing[0].return_ms==62);
  auto begin=[&](uint8_t slot){
    data.lamp_toggle_requests=uint8_t(1u<<slot);lamp.inputs(true,slot);
    assert(data.lamp_test_mask==(1u<<slot));
    const uint32_t before=twai_tx_count;assert(lamp.update(true)&&twai_tx_count==before+1);
    assert(!memcmp(twai_last_tx.data,session_request,8));assert(lamp.handle(session_ack));
  };
  auto stop=[&](uint8_t slot,uint16_t did){
    data.lamp_toggle_requests=uint8_t(1u<<slot);lamp.inputs(true,slot);
    assert(!data.lamp_test_mask&&data.lamp_release_mask==(1u<<slot));
    assert(lamp.update(true));
    const uint8_t release[]={0x04,0x2F,uint8_t(did>>8),uint8_t(did),0x00,0x55,0x55,0x55};
    assert(!memcmp(twai_last_tx.data,release,8));
    auto ack=lampFrame({0x04,0x6F,uint8_t(did>>8),uint8_t(did),0x00,0xAA,0xAA,0xAA});
    assert(lamp.handle(ack)&&!data.lamp_release_mask);
  };

  // Rear fog remains the captured six-byte UDS Single Frame. The scheduler
  // applies independent ON and return holds after each positive response.
  begin(0);
  const uint8_t rear_on[]={0x06,0x2F,0x09,0x4F,0x03,0x05,0x00,0x55};
  assert(lamp.update(true)&&!memcmp(twai_last_tx.data,rear_on,8));
  auto rear_on_ack=lampFrame({0x06,0x6F,0x09,0x4F,0x03,0x05,0x00,0xAA});
  preview_now+=12;assert(lamp.handle(rear_on_ack));
  assert(data.lamp_test[0].on_latency_ms==12);
  const uint32_t rear_before=twai_tx_count;
  preview_now+=62;assert(lamp.update(true)&&twai_tx_count==rear_before);
  preview_now+=1;assert(lamp.update(true)&&twai_tx_count==rear_before+1);
  const uint8_t rear_release[]={0x04,0x2F,0x09,0x4F,0x00,0x55,0x55,0x55};
  assert(!memcmp(twai_last_tx.data,rear_release,8));
  auto rear_release_ack=lampFrame({0x04,0x6F,0x09,0x4F,0x00,0xAA,0xAA,0xAA});
  preview_now+=10;assert(lamp.handle(rear_release_ack));
  assert(data.lamp_test[0].return_latency_ms==10&&data.lamp_test[0].cycles==1);
  const uint32_t rear_off=twai_tx_count;
  preview_now+=61;assert(lamp.update(true)&&twai_tx_count==rear_off);
  preview_now+=1;assert(lamp.update(true)&&twai_tx_count==rear_off+1);
  assert(!memcmp(twai_last_tx.data,rear_on,8));preview_now+=12;assert(lamp.handle(rear_on_ack));
  assert(data.lamp_test[0].actual_period_ms==147&&data.lamp_test[0].effective_hz_x100==680);
  stop(0,0x094F);

  auto exercise_multi=[&](uint8_t slot,uint16_t did,uint8_t parameter){
    begin(slot);
    const uint8_t first[]={0x10,0x08,0x2F,0x09,uint8_t(did),0x03,0x05,parameter};
    assert(lamp.update(true)&&!memcmp(twai_last_tx.data,first,8));
    assert(lamp.handle(flow));const uint32_t before_cf=twai_tx_count;
    preview_now+=4;assert(lamp.update(true)&&twai_tx_count==before_cf);
    preview_now+=1;assert(lamp.update(true)&&twai_tx_count==before_cf+1);
    const uint8_t continuation[]={0x21,0x00,0x00,0x55,0x55,0x55,0x55,0x55};
    assert(!memcmp(twai_last_tx.data,continuation,8));
    auto response_first=lampFrame({0x10,0x08,0x6F,0x09,uint8_t(did),0x03,0x05,parameter});
    const uint32_t before_response=twai_tx_count;assert(lamp.handle(response_first));
    assert(twai_tx_count==before_response+1&&twai_last_tx.data[0]==0x30);
    assert(lamp.handle(response_cf)&&data.lamp_test[slot].commanded_on);
    preview_now+=63;assert(lamp.update(true));
    const uint8_t release[]={0x04,0x2F,uint8_t(did>>8),uint8_t(did),0x00,0x55,0x55,0x55};
    assert(!memcmp(twai_last_tx.data,release,8));
    auto release_ack=lampFrame({0x04,0x6F,uint8_t(did>>8),uint8_t(did),0x00,0xAA,0xAA,0xAA});
    assert(lamp.handle(release_ack)&&data.lamp_test[slot].cycles==1);
    stop(slot,did);
  };
  exercise_multi(1,0x0951,0x00);
  exercise_multi(2,0x0950,0x02);

  data.lamp_toggle_requests=1;lamp.inputs(true,0);
  assert(lamp.update(true)&&!memcmp(twai_last_tx.data,session_request,8));
  auto session_rejected=lampFrame({0x03,0x7F,0x10,0x31,0xAA,0xAA,0xAA,0xAA});
  assert(lamp.handle(session_rejected));
  assert(!data.lamp_test_mask&&!data.lamp_release_mask&&
         !strcmp(data.lamp_test[0].status,"SESSION FAILED"));
  printf("Lamp executor: three configurable pages / measured effective rate / captured SF and ISO-TP payloads / release passed\n");
}
