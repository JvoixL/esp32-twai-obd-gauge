#pragma once
#include "Arduino.h"
#include <memory>
#include <vector>
constexpr int WIFI_AP=2,WIFI_OFF=0;
struct WifiFixture {
  std::string request,response;
  size_t read=0;bool connected=true;int limit=512;
};
inline std::shared_ptr<WifiFixture> wifi_pending;
class WiFiClient {
 public:
  std::shared_ptr<WifiFixture> fixture;
  operator bool()const{return fixture&&fixture->connected;}
  void stop(){if(fixture)fixture->connected=false;}
  void setNoDelay(bool){}
  int available(){return fixture?fixture->request.size()-fixture->read:0;}
  int read(){return available()?uint8_t(fixture->request[fixture->read++]):-1;}
  int write(const uint8_t* data,size_t n){if(!fixture)return 0;n=std::min(n,size_t(fixture->limit));fixture->response.append((const char*)data,n);return n;}
};
class WiFiServer {
 public:
  WiFiServer(int,int){}
  WiFiClient available(){WiFiClient c;c.fixture=wifi_pending;wifi_pending.reset();return c;}
  void begin(){}
  void end(){}
  void setNoDelay(bool){}
};
struct WifiApi {
  bool mode(int){return true;}
  bool softAP(const char*,const char*,int,bool,int){return true;}
  void softAPdisconnect(bool){}
  struct Address {String toString(){return "192.168.4.1";}};
  Address softAPIP(){return {};}
};
inline WifiApi WiFi;
