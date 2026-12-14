#pragma once
#include "wifi_record_server.hpp"
#include <vector>
inline std::vector<uint8_t> fram_fixture(record_export::kBytes,0);
inline uint32_t export_reads=0,export_max_read=0;
bool DriveRecorder::readExportBytes(uint32_t address,void* output,size_t length){++export_reads;export_max_read=std::max(export_max_read,uint32_t(length));if(!model_.data.fram_online||address+length>fram_fixture.size())return false;memcpy(output,fram_fixture.data()+address,length);return true;}
template<class T>void fixturePut(uint32_t address,const T& v){memcpy(fram_fixture.data()+address,&v,sizeof(v));}
void checkWifi(){
  VehicleData d;GaugeModel m(d);m.defaults();DriveRecorder rec(m);WifiRecordServer server(m,rec);
  DriveRecord guarded{};guarded.flags=drive_record::kPedalExtension;PedalRecord guarded_pedal{109,110,80};guarded.crc=drive_record::checksum(guarded,&guarded_pedal);assert(guarded.crc==drive_record::checksum(guarded,&guarded_pedal));++guarded_pedal.pedal1_raw;assert(guarded.crc!=drive_record::checksum(guarded,&guarded_pedal));
  // Ring crosses physical end; one overwritten slot and one corrupt slot excluded.
  rec.index_.head=2;rec.index_.count=4;rec.index_.next_sequence=104;rec.index_.session=9;rec.index_.trend_head=2;rec.index_.trend_count=2;rec.index_.event_generation=2;
  for(int i=0;i<4;++i){DriveRecord r{};r.sequence=100+i;r.session=8+i/2;r.at=1000+i*1000;r.speed=680;r.rpm=2500;r.coolant=920;r.voltage=14200;r.flags=i==0?0:127;PedalRecord p{};
    if(i==1){r.flags|=drive_record::kPedalExtension|drive_record::kPedal1Valid|drive_record::kPedal2Valid|drive_record::kBrakeValid|drive_record::kBrakeSwitchValid|drive_record::kBrakeLightOn;p={109,110,80};fixturePut(drive_record::pedalAddress(1151),p);}
    if(i==2)r.sequence=999;r.crc=drive_record::checksum(r,(r.flags&drive_record::kPedalExtension)?&p:nullptr);if(i==3)r.crc^=1;fixturePut(4096+((1150+i)%1152)*32,r);}
  for(int i=0;i<2;++i){record_export::Trend t{9,uint32_t(i?99999999:1000),92,0,1,0};t.crc=record_export::crc(&t,14);fixturePut(40960+i*16,t);}
  MotionRecord points[2]={{990,100,200,1000,230,-80,1},{1010,900,800,1000,230,-80,0}};
  for(int i=0;i<3;++i){EventHeader h{0x33545645,uint32_t(i==2?3:1+i),9,1000,2,100,record_export::crc(points,sizeof(points)),0};h.crc=record_export::crc(&h,offsetof(EventHeader,crc));fixturePut(81920+i*16384,h);memcpy(fram_fixture.data()+81920+i*16384+sizeof(h),points,sizeof(points));}
  fram_fixture[81920+16384+sizeof(EventHeader)]^=1;
  EventContext context=event_context::capture(d,1000,1,9);fixturePut(event_context::kBase,context);
  uint32_t arg;assert(record_export::unsignedArg("id=123&offset=0","id",arg)&&arg==123);
  for(const char* bad:{"id=-1","id=4294967296","id=","id=1&id=2","id=1.0","id=+1"})assert(!record_export::unsignedArg(bad,"id",arg));
  auto request=[&](std::string url,std::string method="GET",int limit=512){
    auto f=std::make_shared<WifiFixture>();f->request=method+" "+url+" HTTP/1.1\r\nHost: 192.168.4.1\r\n\r\n";f->limit=limit;wifi_pending=f;
    for(int i=0;i<5000&&f->connected;++i){preview_now+=10;const uint32_t before=export_reads;server.update();assert(export_reads-before<=1);}
    assert(!f->connected);return f->response;
  };
  rec.capturing_=rec.writing_=true;rec.pre_count_=9;rec.event_count_points_=17;
  assert(!d.wifi_online);m.toggle_wifi=true;server.update();
  assert(d.wifi_online&&d.wifi_password.length()==12&&d.fram_writes_paused&&d.ble_paused_for_wifi&&rec.writesPaused());
  assert(!rec.capturing_&&!rec.writing_&&!rec.pre_count_&&!rec.event_count_points_);
  const auto status=request("/api/status");
  assert(status.find("\"recording_paused\":true")!=std::string::npos&&status.find("\"v1_paused\":true")!=std::string::npos);
  assert(request("/api/data?id=1&kind=records&offset=0").find("409 Conflict")!=std::string::npos);
  assert(request("/api/snapshot","POST").find("503 Service Unavailable")!=std::string::npos);
  d.fram_online=true;assert(request("/api/snapshot","POST").find("200 OK")!=std::string::npos);
  for(int i=0;i<1000&&!server.ready_;++i){preview_now+=10;server.update();}
  assert(server.ready_&&export_max_read==256);assert(server.copy_->record_count==2&&server.copy_->trend_count==1&&server.copy_->events[0]&&!server.copy_->events[1]&&!server.copy_->events[2]);
  const std::string id=std::to_string(server.copy_->id);
  const auto records=request("/api/data?id="+id+"&kind=records&offset=0","GET",7);
  assert(records.find("\"speed_kmh\":null")!=std::string::npos&&records.find("\"speed_kmh\":68.0")!=std::string::npos&&records.find("\"pedal_position_pct\":42.7")!=std::string::npos&&records.find("\"pedal_position2_pct\":43.1")!=std::string::npos&&records.find("\"pedal_travel_pct\":40.6")!=std::string::npos&&records.find("\"brake_pressure_bar\":32.0")!=std::string::npos&&records.find("\"brake_light_on\":true")!=std::string::npos&&records.find("\"sequence\":999")==std::string::npos);
  std::ofstream("tmp/wifi-records-response.txt",std::ios::binary)<<records;
  const auto event=request("/api/data?id="+id+"&kind=event&slot=0&offset=0");assert(event.find("\"relative_ms\":-10")!=std::string::npos&&event.find("\"clock_seconds\":null")!=std::string::npos&&event.find("\"longitudinal_g\":null")!=std::string::npos);
  std::ofstream("tmp/wifi-event-response.txt",std::ios::binary)<<event;
  assert(request("/api/data?id="+id+"&kind=event&slot=3&offset=0").find("404 Not Found")!=std::string::npos);
  assert(request("/api/data?id="+id+"&kind=records&offset=3").find("400 Bad Request")!=std::string::npos);
  assert(request("/api/data?id=4294967296&kind=records&offset=0").find("400 Bad Request")!=std::string::npos);
  auto csv=request("/download/records.csv?id="+id);assert(csv.find("Content-Disposition: attachment")!=std::string::npos&&csv.find("pedal_position_pct,pedal_position2_pct,pedal_travel_pct,brake_pressure_bar,brake_light_on")!=std::string::npos&&csv.find("100,8,1000,,,,,,,,,,,,,,0\r\n")!=std::string::npos&&csv.find("42.7,43.1,40.6,32.0,true")!=std::string::npos);std::ofstream("tmp/wifi-csv-response.txt",std::ios::binary)<<csv;
  assert(request("/").find("驾驶记录，随时回看")!=std::string::npos);
  assert(request("/api/snapshot").find("405 Method Not Allowed")!=std::string::npos);
  request("/api/snapshot","POST");assert(request("/api/data?id="+id+"&kind=records&offset=0").find("409 Conflict")!=std::string::npos);
  // A stalled peer yields to subsequent updates and is closed after 5 seconds.
  auto stalled=std::make_shared<WifiFixture>();stalled->request="GET / HTTP/1.1\r\n\r\n";stalled->limit=0;wifi_pending=stalled;
  for(int i=0;i<700&&stalled->connected;++i){preview_now+=10;server.update();}assert(!stalled->connected);
  auto pending=std::make_shared<WifiFixture>();pending->request="GET /";wifi_pending=pending;server.update();m.toggle_wifi=true;server.update();
  assert(!d.wifi_online&&!server.copy_&&!pending->connected&&!d.fram_writes_paused&&!d.ble_paused_for_wifi&&!rec.writesPaused());
  // A forgotten download session closes after ten minutes and resumes recording.
  m.toggle_wifi=true;server.update();assert(d.wifi_online&&rec.writesPaused());preview_now+=WifiRecordServer::kSessionMs;server.update();
  assert(!d.wifi_online&&!rec.writesPaused()&&!d.fram_writes_paused&&!d.ble_paused_for_wifi&&std::string(d.wifi_notice.c_str()).find("超时")!=std::string::npos);
  // Wi-Fi menu toggles are actions, readonly details cannot modify configuration.
  lgfx::LGFX_Device disp;GaugeUi ui(disp,m,rec);auto& menu=ui.menu_;menu.group_=13;menu.row_=0;m.toggle_wifi=false;menu.confirm();menu.back();assert(!m.toggle_wifi);menu.confirm();menu.confirm();assert(m.toggle_wifi);
  menu.row_=1;menu.confirm();assert(!menu.editing_);d.speed_kph.set(20,millis());menu.row_=0;m.toggle_wifi=false;menu.confirm();assert(!m.toggle_wifi&&!menu.editing_);
  printf("Wi-Fi: paused FRAM/V1 / ten-minute recovery / bounded copy / CRC / events / pagination / cleanup / menu locks passed\n");
}
