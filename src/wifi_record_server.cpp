#include "wifi_record_server.hpp"
#include "recorder_web_page.hpp"
#include <cstdlib>
#include <cerrno>
#ifndef GAUGE_HOST_PREVIEW
#include <esp_system.h>
#include <lwip/sockets.h>
#endif

namespace {
uint32_t randomWord(){
#ifdef GAUGE_HOST_PREVIEW
  static uint32_t word=0x8abcd123;return ++word;
#else
  return esp_random();
#endif
}
const char* reason(uint16_t r){return r==100?"G 值事件":r>=1&&r<=kMetricCount?kMetrics[r-1].chinese:"手动标记";}
}
bool WifiRecordServer::start(){
  auto& d=model_.data;
  if(!WiFi.mode(WIFI_AP)){d.wifi_notice="热点启动失败";return false;}
  char name[24],password[13];
#ifdef GAUGE_HOST_PREVIEW
  const uint32_t suffix=0x123456;
#else
  const uint32_t suffix=(ESP.getEfuseMac()>>24)&0xffffff;
#endif
  snprintf(name,sizeof(name),"OBD-Gauge-%06lX",(unsigned long)suffix);
  const char alphabet[]="23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
  for(int i=0;i<12;++i)password[i]=alphabet[randomWord()%(sizeof(alphabet)-1)];password[12]=0;
  if(!WiFi.softAP(name,password,1,false,2)){WiFi.mode(WIFI_OFF);d.wifi_notice="热点启动失败";return false;}
  server_.begin();server_.setNoDelay(true);recorder_.setWritesPaused(true);started_at_=millis();
  d.wifi_ssid=name;d.wifi_password=password;d.wifi_address=WiFi.softAPIP().toString();d.wifi_remaining_seconds=kSessionMs/1000;
  d.wifi_online=true;d.ble_paused_for_wifi=true;d.wifi_notice="记录已暂停；打开网页读取";failed_=false;serial_=randomWord();model_.notice="Wi-Fi 已开启；FRAM 与 V1 已暂停";return true;
}
void WifiRecordServer::stop(bool timed_out){
  client_.stop();server_.end();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);
  free(copy_);copy_=nullptr;copying_=validating_=ready_=sending_=false;body_=Body::None;
  recorder_.setWritesPaused(false);
  auto& d=model_.data;d.wifi_online=false;d.ble_paused_for_wifi=false;d.wifi_remaining_seconds=0;d.wifi_copy_percent=0;d.wifi_password="";
  d.wifi_notice=timed_out?"热点超时关闭；记录已恢复":"热点已关闭；记录已恢复";model_.notice=d.wifi_notice;
}
bool WifiRecordServer::capture(){
  if(copying_||validating_)return true;
  if(!model_.data.fram_online){failed_=true;error(503,"FRAM 离线，无法读取记录。");return false;}
  if(!copy_)copy_=static_cast<record_export::Snapshot*>(ps_calloc(1,sizeof(record_export::Snapshot)));
  if(!copy_){failed_=true;error(503,"扩展内存不足，无法创建记录副本。");model_.data.wifi_notice="副本内存不足";return false;}
  copy_->begin(recorder_.exportIndex(),millis(),++serial_);copied_=0;ready_=false;copying_=true;failed_=false;
  model_.data.wifi_copy_percent=0;model_.data.wifi_notice="读取副本 0%";return true;
}
void WifiRecordServer::update(){
  if(model_.toggle_wifi){model_.toggle_wifi=false;if(model_.data.wifi_online)stop();else start();}
  if(!model_.data.wifi_online)return;
  const uint32_t elapsed=millis()-started_at_;
  if(elapsed>=kSessionMs){stop(true);return;}
  model_.data.wifi_remaining_seconds=(kSessionMs-elapsed+999)/1000;
  if(copying_){
    const uint32_t n=std::min(uint32_t(256),record_export::kBytes-copied_);
    if(!recorder_.readExportBytes(copied_,copy_->bytes+copied_,n)){copying_=false;ready_=false;failed_=true;model_.data.wifi_notice="FRAM 读取失败，请重试";}
    else{copied_+=n;model_.data.wifi_copy_percent=copied_*90/record_export::kBytes;
      model_.data.wifi_notice=String("读取副本 ")+model_.data.wifi_copy_percent+"%";
      if(copied_==record_export::kBytes){copying_=false;validating_=true;model_.data.wifi_notice="副本校验中";}
    }
  }else if(validating_){
    if(copy_->validateStep()){validating_=false;ready_=true;model_.data.wifi_copy_percent=100;model_.data.wifi_notice=String("副本就绪 ")+copy_->record_count+" 条";}
  }
  httpStep();
}
void WifiRecordServer::prepare(const char* type,int code,const char* download){
  const char* status=code==200?"OK":code==400?"Bad Request":code==404?"Not Found":code==405?"Method Not Allowed":code==409?"Conflict":"Service Unavailable";
  buffer_size_=snprintf(buffer_,sizeof(buffer_),"HTTP/1.1 %d %s\r\nContent-Type: %s\r\nCache-Control: no-store\r\nConnection: close\r\nX-Content-Type-Options: nosniff\r\n%s%s%s\r\n",code,status,type,download?"Content-Disposition: attachment; filename=\"":"",download?download:"",download?"\"\r\n":"");
  buffer_sent_=0;sending_=true;page_offset_=0;body_phase_=0;emitted_=0;
}
void WifiRecordServer::error(int code,const char* msg){body_=Body::Text;snprintf(text_,sizeof(text_),"{\"error\":\"%s\"}",msg);prepare("application/json; charset=utf-8",code);}
void WifiRecordServer::httpStep(){
  if(!client_){client_=server_.available();if(!client_)return;client_.setNoDelay(true);request_size_=headers_size_=0;tail_=0;sending_=false;last_io_=millis();}
  if(millis()-last_io_>5000){client_.stop();return;}
  if(!sending_){
    for(int n=0;n<256&&client_.available();++n){int c=client_.read();if(c<0)break;last_io_=millis();++headers_size_;
      if(headers_size_>4096){error(400,"请求过长。");break;}
      if(request_size_==0||request_[request_size_-1]!='\n'){
        if(request_size_>=sizeof(request_)-1){error(400,"请求地址过长。");break;}
        request_[request_size_++]=char(c);request_[request_size_]=0;
      }
      tail_=(tail_<<8)|uint8_t(c);if(tail_==0x0d0a0d0a){route();break;}
    }
    return;
  }
  if(buffer_sent_==buffer_size_){buffer_sent_=buffer_size_=0;if(!bodyStep()){client_.stop();return;}}
#ifdef GAUGE_HOST_PREVIEW
  const int n=client_.write((const uint8_t*)buffer_+buffer_sent_,std::min(512,int(buffer_size_-buffer_sent_)));
#else
  // WiFiClient::write retries synchronously under backpressure. Use one
  // nonblocking socket send so a stalled browser cannot hold up acquisition.
  const int n=::send(client_.fd(),buffer_+buffer_sent_,std::min(512,int(buffer_size_-buffer_sent_)),MSG_DONTWAIT);
#endif
  if(n>0){buffer_sent_+=n;last_io_=millis();}else if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)client_.stop();
}
void WifiRecordServer::route(){
  char method[8],path[192];if(sscanf(request_,"%7s %191s",method,path)!=2){error(400,"请求无效。");return;}
  const bool post=strcmp(method,"POST")==0;if(strcmp(method,"GET")!=0&&!post){error(405,"仅支持查看和下载。");return;}
  char* query=strchr(path,'?');if(query)*query++=0;
  if(strcmp(path,"/api/snapshot")==0){if(!post){error(405,"请从网页刷新副本。");return;}if(capture()){body_=Body::Text;snprintf(text_,sizeof(text_),"{\"copying\":true}");prepare("application/json");}return;}
  if(post){error(405,"此地址只允许读取。");return;}
  if(strcmp(path,"/")==0){body_=Body::Page;prepare("text/html; charset=utf-8");return;}
  if(strcmp(path,"/api/status")==0){
    body_=Body::Text;const bool busy=copying_||validating_;
    snprintf(text_,sizeof(text_),"{\"firmware\":\"%s\",\"fram\":%s,\"recording_paused\":true,\"v1_paused\":true,\"remaining_seconds\":%u,\"copying\":%s,\"ready\":%s,\"id\":%lu,\"captured_ms\":%lu,\"percent\":%u,\"records\":%u,\"trends\":%u,\"error\":%s}",kFirmwareVersion,model_.data.fram_online?"true":"false",model_.data.wifi_remaining_seconds,busy?"true":"false",ready_?"true":"false",(unsigned long)(copy_?copy_->id:0),(unsigned long)(copy_?copy_->captured_at:0),model_.data.wifi_copy_percent,ready_?copy_->record_count:0,ready_?copy_->trend_count:0,failed_?"\"副本读取失败，请刷新重试。\"":"null");
    prepare("application/json; charset=utf-8");return;
  }
  const bool events=strcmp(path,"/api/events")==0,data=strcmp(path,"/api/data")==0;
  bool download=false;kind_=0;slot_=0;csv_=false;
  if(strcmp(path,"/download/records.csv")==0){download=csv_=true;kind_=0;}
  else if(strcmp(path,"/download/trends.csv")==0){download=csv_=true;kind_=1;}
  else if(strcmp(path,"/download/event.csv")==0){download=csv_=true;kind_=2;}
  if(!events&&!data&&!download){error(404,"未找到页面。");return;}
  uint32_t id=0,offset=0,slot=0;
  if(!record_export::unsignedArg(query,"id",id)){error(400,"副本编号无效。");return;}
  if(!ready_||id!=copy_->id){error(409,"副本已变化或尚未就绪，请刷新页面。");return;}
  if(events){body_=Body::Events;row_=0;end_=3;prepare("application/json; charset=utf-8");return;}
  if(data){
    const char* kind=nullptr;for(const char* q=query;q&&*q;){if(strncmp(q,"kind=",5)==0){kind=q+5;break;}q=strchr(q,'&');if(q)++q;}
    if(!kind){error(400,"请选择记录类型。");return;}
    auto equal=[&](const char* value){const size_t n=strlen(value);return strncmp(kind,value,n)==0&&(kind[n]==0||kind[n]=='&');};
    if(equal("records"))kind_=0;else if(equal("trends"))kind_=1;else if(equal("event"))kind_=2;else {error(400,"记录类型无效。");return;}
    if(!record_export::unsignedArg(query,"offset",offset)){error(400,"记录位置无效。");return;}
  }
  if(kind_==2){if(!record_export::unsignedArg(query,"slot",slot)||slot>=3||!copy_->events[slot]){error(404,"没有通过校验的事件。");return;}slot_=slot;}
  const uint32_t total=kind_==0?copy_->record_count:kind_==1?copy_->trend_count:copy_->event(slot_).count;
  if(offset>total){error(400,"记录位置超出范围。");return;}
  body_=Body::Rows;row_=offset;end_=download?total:std::min(total,offset+32);
  if(csv_){snprintf(text_,sizeof(text_),"\xef\xbb\xbf%s\r\n",kind_==0?"sequence,session,uptime_ms,speed_kmh,rpm,coolant_c,oil_c,boost_bar,voltage_v,longitudinal_g,lateral_g,pedal_position_pct,pedal_position2_pct,pedal_travel_pct,brake_pressure_bar,brake_light_on,flags":kind_==1?"session,uptime_ms,metric,value,unit,valid":"session,trigger_ms,clock_seconds,reason_code,uptime_ms,relative_ms,longitudinal_g,lateral_g,vertical_g,pitch_deg,roll_deg,flags");}
  else snprintf(text_,sizeof(text_),"{\"id\":%lu,\"total\":%lu,\"rows\":[",(unsigned long)copy_->id,(unsigned long)total);
  prepare(csv_?"text/csv; charset=utf-8":"application/json; charset=utf-8",200,csv_?(kind_==0?"records.csv":kind_==1?"trends.csv":"event.csv"):nullptr);
}
size_t WifiRecordServer::formatRow(char* out,size_t size,uint32_t row,bool csv){
  if(body_==Body::Events){if(!copy_->events[row])return 0;auto h=copy_->event(row);auto c=copy_->context(row);char time[24];record_export::number(time,sizeof(time),c.flags&1,c.seconds,0);
    return snprintf(out,size,"{\"slot\":%lu,\"session\":%lu,\"trigger_ms\":%lu,\"clock_seconds\":%s,\"reason_code\":%u,\"reason\":\"%s\",\"count\":%u}",(unsigned long)row,(unsigned long)h.session,(unsigned long)h.at,time,h.reason,reason(h.reason),h.count);
  }
  char v[14][24];
  if(kind_==0){auto r=copy_->record(row);auto p=copy_->pedal(row);const float values[]={r.speed/10.f,float(r.rpm),r.coolant/10.f,r.oil/10.f,r.boost/1000.f,r.voltage/1000.f,r.gx/1000.f,r.gy/1000.f};const int dec[]={1,0,1,1,3,3,3,3};
    for(int i=0;i<8;++i){record_export::number(v[i],sizeof(v[i]),r.flags&(1<<std::min(i,6)),values[i],dec[i]);if(csv&&strcmp(v[i],"null")==0)v[i][0]=0;}
    record_export::number(v[8],sizeof(v[8]),r.flags&drive_record::kPedal1Valid,drive_record::pedalPct(p.pedal1_raw),1);
    record_export::number(v[9],sizeof(v[9]),r.flags&drive_record::kPedal2Valid,drive_record::pedalPct(p.pedal2_raw),1);
    record_export::number(v[10],sizeof(v[10]),r.flags&drive_record::kPedal1Valid,drive_record::pedalTravelPct(p.pedal1_raw),1);
    record_export::number(v[11],sizeof(v[11]),r.flags&drive_record::kBrakeValid,drive_record::brakeBar(p.brake_half_bar_offset),1);
    if(r.flags&drive_record::kBrakeSwitchValid)snprintf(v[12],sizeof(v[12]),"%s",r.flags&drive_record::kBrakeLightOn?"true":"false");else snprintf(v[12],sizeof(v[12]),"null");
    if(csv)for(int i=8;i<13;++i)if(strcmp(v[i],"null")==0)v[i][0]=0;
    return snprintf(out,size,csv?"%lu,%lu,%lu,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%u\r\n":"{\"sequence\":%lu,\"session\":%lu,\"uptime_ms\":%lu,\"speed_kmh\":%s,\"rpm\":%s,\"coolant_c\":%s,\"oil_c\":%s,\"boost_bar\":%s,\"voltage_v\":%s,\"longitudinal_g\":%s,\"lateral_g\":%s,\"pedal_position_pct\":%s,\"pedal_position2_pct\":%s,\"pedal_travel_pct\":%s,\"brake_pressure_bar\":%s,\"brake_light_on\":%s,\"flags\":%u}",(unsigned long)r.sequence,(unsigned long)r.session,(unsigned long)r.at,v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10],v[11],v[12],r.flags);
  }
  if(kind_==1){auto t=copy_->trend(row);record_export::number(v[0],sizeof(v[0]),t.valid,t.value,4);if(csv&&!t.valid)v[0][0]=0;
    return snprintf(out,size,csv?"%lu,%lu,%u,%s,%s,%u\r\n":"{\"session\":%lu,\"uptime_ms\":%lu,\"metric\":%u,\"value\":%s,\"unit\":\"%s\",\"valid\":%u}",(unsigned long)t.session,(unsigned long)t.at,t.metric,v[0],model_.trendSpec(t.metric).unit,t.valid);
  }
  auto p=copy_->point(slot_,row);auto h=copy_->event(slot_);auto c=copy_->context(slot_);const float values[]={p.gx/1000.f,p.gy/1000.f,p.gz/1000.f,p.pitch/100.f,p.roll/100.f};
  for(int i=0;i<5;++i){record_export::number(v[i],sizeof(v[i]),(p.flags&1)&&!(p.flags&2),values[i],i<3?3:2);if(csv&&strcmp(v[i],"null")==0)v[i][0]=0;}
  record_export::number(v[5],sizeof(v[5]),c.flags&1,c.seconds,0);if(csv&&!(c.flags&1))v[5][0]=0;
  return snprintf(out,size,csv?"%lu,%lu,%s,%u,%lu,%ld,%s,%s,%s,%s,%s,%u\r\n":"{\"session\":%lu,\"trigger_ms\":%lu,\"clock_seconds\":%s,\"reason_code\":%u,\"uptime_ms\":%lu,\"relative_ms\":%ld,\"longitudinal_g\":%s,\"lateral_g\":%s,\"vertical_g\":%s,\"pitch_deg\":%s,\"roll_deg\":%s,\"flags\":%u}",(unsigned long)h.session,(unsigned long)h.at,v[5],h.reason,(unsigned long)p.at,(long)int32_t(p.at-h.at),v[0],v[1],v[2],v[3],v[4],p.flags);
}
bool WifiRecordServer::bodyStep(){
  if(body_==Body::Text||body_==Body::Page){const char* source=body_==Body::Page?recorder_web::page:text_;const size_t length=strlen(source);if(page_offset_>=length)return false;
    buffer_size_=std::min<size_t>(512u,size_t(length-page_offset_));memcpy(buffer_,source+page_offset_,buffer_size_);page_offset_+=buffer_size_;return true;}
  if(body_!=Body::Rows&&body_!=Body::Events)return false;
  if(body_phase_==0){const char* opening=body_==Body::Events?"{\"events\":[":text_;buffer_size_=strlen(opening);memcpy(buffer_,opening,buffer_size_);body_phase_=1;return true;}
  if(body_phase_==2)return false;
  while(row_<end_&&buffer_size_<600){char line[640];const size_t n=formatRow(line,sizeof(line),row_,csv_);if(n>=sizeof(line)){error(503,"记录格式异常。");return true;}
    if(n){const bool comma=!csv_&&emitted_;if(buffer_size_+n+comma+2>sizeof(buffer_))break;if(comma)buffer_[buffer_size_++]=',';memcpy(buffer_+buffer_size_,line,n);buffer_size_+=n;++emitted_;}++row_;
  }
  if(row_==end_){if(!csv_){memcpy(buffer_+buffer_size_,"]}",2);buffer_size_+=2;}body_phase_=2;}
  return buffer_size_!=0;
}
