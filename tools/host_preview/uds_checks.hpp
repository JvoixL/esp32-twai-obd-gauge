#pragma once
#define private public
#include "uds_client.hpp"
#undef private

inline void checkUdsPolling(){
  const uint32_t saved=preview_now;
  VehicleData data;GaugeModel model(data);model.begin();model.config.data_source=0;
  UdsClient client(model);assert(client.begin(1,2));assert(twai_installed_rx_queue_len==32);
  preview_now=100000;
  client.update(1);assert(data.uds_requests==1);
  // An outstanding transaction must not be replaced, even without a rate cap.
  client.update(1);assert(data.uds_requests==1);
  client.finishTransaction();
  preview_now+=1;client.update(1);assert(data.uds_requests==2);
  client.finishTransaction();
  UdsClient::PollJob gear={0x7e0,0x7e8,0x14cb,500,5000,0,1u<<6,0};
  assert(client.periodFor(gear,1u<<6,0)==500);
  uint8_t pressed=1,released=0;
  client.decode(0x16d5,&pressed,1);
  assert(client.gear_accelerate_&&client.periodFor(gear,1u<<6,0)==200);
  preview_now+=2000;client.decode(0x16d5,&pressed,1);
  preview_now+=2000;assert(client.periodFor(gear,1u<<6,0)==200);
  client.decode(0x16d5,&released,1);
  preview_now+=2999;assert(client.periodFor(gear,1u<<6,0)==200);
  preview_now+=1;assert(client.periodFor(gear,1u<<6,0)==500);
  assert(client.periodFor(gear,0,0)==5000);
  // New diagnostic pages are foreground-only. Their decoded offsets come
  // directly from the validated 199D and 1F07 captures.
  UdsClient::PollJob lamp_current={0x70e,0x778,0x199d,1000,1000,0,1u<<kLampCurrentPage,0};
  assert(client.periodFor(lamp_current,1u<<kLampCurrentPage,0)==1000);
  model.lamp_current_hz=5;assert(client.periodFor(lamp_current,1u<<kLampCurrentPage,0)==200);
  model.lamp_current_hz=10;assert(client.periodFor(lamp_current,1u<<kLampCurrentPage,0)==100);
  model.lamp_current_hz=1;
  UdsClient::PollJob paddle={0x710,0x77a,0x1f07,100,100,0,1u<<kPaddleTestPage,0};
  assert(!client.pollAllowed(lamp_current,0,preview_now));
  assert(client.pollAllowed(lamp_current,kLampCurrentPage,preview_now));
  assert(!client.pollAllowed(paddle,0,preview_now));
  assert(client.pollAllowed(paddle,kPaddleTestPage,preview_now));
  uint8_t currents[70]={};
  auto setCurrent=[&](uint8_t channel,uint16_t ma){currents[channel*2]=ma>>8;currents[channel*2+1]=ma;};
  setCurrent(4,990);setCurrent(5,1050);setCurrent(20,550);setCurrent(21,540);setCurrent(22,230);
  setCurrent(12,304);setCurrent(13,544);
  for(uint8_t ch:{0,1,16,17,18,19,25,26,28,29})setCurrent(ch,100+ch);
  client.decode(0x199d,currents,sizeof(currents));
  assert(data.lamp_current.valid&&data.lamp_current.lnl_ma==304&&data.lamp_current.rnl_ma==544);
  for(int ch=0;ch<35;++ch)assert(data.lamp_current.channels_ma[ch]==(uint16_t(currents[ch*2])<<8|currents[ch*2+1]));
  assert(data.lamp_current.lb_ma==550&&data.lamp_current.mb_ma==230&&data.lamp_current.rb_ma==540);
  setCurrent(12,320);setCurrent(13,560);setCurrent(20,570);setCurrent(21,450);
  client.decode(0x199d,currents,sizeof(currents));
  assert(data.lamp_current.lnl_ma==320&&data.lamp_current.rnl_ma==560);
  assert(data.lamp_current.lb_ma==570&&data.lamp_current.rb_ma==450);
  setCurrent(12,0);setCurrent(13,0);client.decode(0x199d,currents,sizeof(currents));
  assert(data.lamp_current.valid&&data.lamp_current.lnl_ma==0&&data.lamp_current.rnl_ma==0);
  const uint8_t humidity_samples[][6]={{2,0x19,2,0x72,0x7e,0x73},
    {2,0x2d,2,0x72,0x7e,0x82},{2,0x1e,2,0x72,0x7e,0x76},{2,0x1d,2,0x72,0x7e,0x75}};
  const float expected_humidity[]={57.5f,65.f,59.f,58.5f};
  for(int i=0;i<4;++i){client.decode(0x1953,humidity_samples[i],6);
    assert(data.humidity_pct.valid&&data.humidity_pct.value==expected_humidity[i]);}
  client.decode(0x1953,humidity_samples[0],5);
  assert(data.humidity_pct.value==58.5f);
  const uint8_t invalid_humidity[]={2,0x19,2,0x72,0x7e,0xff};
  client.decode(0x1953,invalid_humidity,6);assert(!data.humidity_pct.valid);
  UdsClient::PollJob switch_light={0x773,0x7dd,0x02c1,10000,10000,0,0,0};
  assert(!client.pollAllowed(switch_light,0,preview_now));
  data.v1.active=true;
  assert(client.pollAllowed(switch_light,0,preview_now));
  const uint8_t lights_on[]={0x64},lights_off[]={0x00};
  client.decode(0x02c1,lights_on,1);
  assert(data.switch_illumination_valid&&data.switch_illumination_raw==100&&
         data.switch_illumination_updated_at==preview_now);
  client.decode(0x02c1,lights_off,1);
  assert(data.switch_illumination_raw==0);
  const uint8_t paddle_down[]={0x16,0,0,0,0x90,0,0x01,0};client.decode(0x1f07,paddle_down,sizeof(paddle_down));
  assert(data.paddle.valid&&data.paddle.counter==6&&data.paddle.mfl_trigger==1);
  assert(data.paddle.brand==0&&data.paddle.model==9&&data.paddle.down&&!data.paddle.up);
  const uint8_t paddle_up[]={0x1c,0,0,0,0x90,0,0x02,0};client.decode(0x1f07,paddle_up,sizeof(paddle_up));
  assert(!data.paddle.down&&data.paddle.up&&data.paddle.raw==2);
  // BOOST must remain available without an ambient pressure response.
  const uint8_t pressure[]={0x32,0x00};client.decode(0x11f0,pressure,2);
  assert(data.boost_bar_abs.valid&&!data.ambient_pressure_bar_abs.valid);
  assert(model.value(21).valid&&model.value(21).value==data.boost_bar_abs.value);
  // Exercise the real scheduler: background GPS and disabled 58xd never poll.
  VehicleData quiet_data;GaugeModel quiet_model(quiet_data);quiet_model.begin();
  quiet_model.config.data_source=0;quiet_model.config.auto_brightness=0;
  UdsClient quiet(quiet_model);assert(quiet.begin(1,2));
  preview_now=200000;
  auto run=[&](uint8_t page,uint32_t duration,bool allow_light,bool allow_gps){
    int light_count=0,gps_count=0;uint32_t prev_5f=0,prev_light=0;
    for(uint32_t t=0;t<duration;t+=10){
      quiet.update(page);
      if(quiet.active_job_>=0){
        if(quiet.active_request_id_==0x773){
          if(prev_5f)assert(uint32_t(preview_now-prev_5f)>=1000);
          prev_5f=preview_now;
          if(quiet.active_did_==0x02C2){assert(allow_light);++light_count;
            if(prev_light)assert(uint32_t(preview_now-prev_light)>=10000);
            prev_light=preview_now;
          }else{assert(allow_gps);++gps_count;}
        }
        quiet.finishTransaction();
      }
      preview_now+=10;
    }
    if(allow_light)assert(light_count>=2);
    if(allow_gps)assert(gps_count>=2);
  };
  run(1,70000,false,false);
  quiet_model.config.auto_brightness=1;run(1,31000,true,false);
  run(7,31000,true,true);
  quiet_model.config.auto_brightness=0;run(1,70000,false,false);
  // Cooldown comparisons must also work across millis() rollover.
  UdsClient::PollJob gps={0x773,0x7dd,0x2430,10000,60000,0,1u<<7,0};
  quiet.have_5f_request_=true;quiet.last_5f_request_at_=0xffffff00u;
  assert(!quiet.pollAllowed(gps,7,0x2e7u));
  assert(quiet.pollAllowed(gps,7,0x2e8u));
  preview_now=saved;
  // Two-stage color list: never publish a partial list on transport failure.
  {
    VehicleData pd;GaugeModel pm(pd);pm.begin();UdsClient pc(pm);
    uint8_t base[33]={0x62,0x0a,0x28},extended[63]={0x62,0x05,0x86};
    for(int i=3;i<33;++i)base[i]=uint8_t(i*3);
    for(int i=3;i<63;++i)extended[i]=uint8_t(i*2);
    auto arm=[&](int stage){pc.special_=1;pc.service_=0x22;pc.palette_stage_=stage;
      pc.active_did_=stage==1?0x0a28:0x0586;pc.active_job_=100;pc.active_ecu_=-1;pd.palette_busy=true;};
    pd.speed_kph.set(0,preview_now);
    pc.palette_stage_=2;pc.active_job_=-1;
    const int palette_ecu=pc.ecuIndex(0x70e);
    pd.ecu_diagnostics[palette_ecu].backoff_until=preview_now+1000;
    const uint32_t requests_before=twai_tx_count;
    assert(pc.startSpecial()&&twai_tx_count==requests_before);
    pd.ecu_diagnostics[palette_ecu].backoff_until=0;pc.palette_stage_=0;
    pd.palette_count=30;pd.palette[29]=0x1234;pd.palette_changed=false;
    arm(1);pc.processPayload(base,sizeof(base));assert(pc.palette_stage_==2&&pd.palette_count==30&&!pd.palette_changed);
    arm(2);pc.failTransaction(UdsClient::FailureKind::kTimeout);
    assert(pc.palette_stage_==2&&pd.palette_busy&&pd.palette[29]==0x1234);
    arm(2);pc.processPayload(extended,sizeof(extended));
    assert(pd.palette_count==30&&!pd.palette_busy&&pd.palette_changed);
    const uint16_t last=pd.palette[29];pd.palette_changed=false;pc.palette_extension_retries_=0;
    for(int i=0;i<3;++i){arm(2);pc.failTransaction(UdsClient::FailureKind::kTimeout);}
    assert(!pd.palette_busy&&pd.palette_count==30&&pd.palette[29]==last&&!pd.palette_changed);
    arm(2);const uint8_t unsupported[]={0x7f,0x22,0x31};pc.processPayload(unsupported,3);
    assert(pd.palette_count==10&&!pd.palette_busy&&pd.palette_changed);
    pc.palette_extension_unsupported_=false;arm(1);pc.processPayload(base,sizeof(base));
    arm(2);pc.processPayload(extended,sizeof(extended));assert(pd.palette_count==30);
    for(int i=3;i<63;++i)extended[i]=0;
    arm(1);pc.processPayload(base,sizeof(base));arm(2);pc.processPayload(extended,sizeof(extended));
    assert(pd.palette_count==10&&!pd.palette_busy);
    // Deliver the two long responses as real ISO-TP first/consecutive frames.
    auto deliver=[&](const uint8_t* payload,size_t length){
      twai_message_t frame={};frame.identifier=0x778;frame.data_length_code=8;
      frame.data[0]=0x10|uint8_t(length>>8);frame.data[1]=uint8_t(length);
      memcpy(frame.data+2,payload,6);pc.handleFrame(frame);
      assert(twai_last_tx.identifier==0x70e&&twai_last_tx.data[0]==0x30);
      size_t offset=6;uint8_t sequence=1;
      while(offset<length){frame.data[0]=0x20|(sequence++&15);
        const size_t count=std::min(size_t(7),length-offset);
        memset(frame.data+1,0xaa,7);memcpy(frame.data+1,payload+offset,count);
        pc.handleFrame(frame);offset+=count;}
    };
    for(int i=3;i<63;++i)extended[i]=uint8_t(i);
    arm(1);pc.processPayload(base,sizeof(base));arm(2);
    pc.active_request_id_=0x70e;pc.active_response_id_=0x778;
    deliver(extended,sizeof(extended));assert(pd.palette_count==30&&pd.palette[29]!=0);
    uint8_t current_payload[73]={0x62,0x19,0x9d};
    current_payload[3+12*2]=0x01;current_payload[3+12*2+1]=0x30;
    pc.special_=0;pc.active_job_=100;pc.service_=0x22;pc.active_did_=0x199d;
    deliver(current_payload,sizeof(current_payload));
    assert(pd.lamp_current.valid&&pd.lamp_current.channels_ma[12]==304);
    printf("Palette: full 30 / timeout retry / preserve cache / explicit unsupported / empty extension passed\n");
  }
  preview_now=saved;
  printf("UDS polling: no global cap / single transaction / clutch hysteresis / absolute boost passed\n");
}
