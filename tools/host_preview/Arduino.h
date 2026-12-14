#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <string>
#include <algorithm>
#define PROGMEM
#define memcpy_P memcpy
class HardwareSPI;
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define DEC 10
#define HEX 16
#define pgm_read_byte(p) (*(const uint8_t*)(p))
#define pgm_read_word(p) (*(const uint16_t*)(p))
#define pgm_read_dword(p) (*(const uint32_t*)(p))
#define pgm_read_ptr(p) (*(const void* const*)(p))
inline uint32_t preview_now=300000;
inline unsigned long millis(){return preview_now;}
inline unsigned long micros(){return preview_now*1000;}
inline void delay(unsigned long){}
inline void delayMicroseconds(unsigned int){}
inline void pinMode(int,int){}
inline void digitalWrite(int,int){}
inline int digitalRead(int){return 0;}
inline void* ps_calloc(size_t n,size_t s){return calloc(n,s);}
template<class T,class U,class V> inline T constrain(T x,U lo,V hi){return std::max(T(lo),std::min(T(hi),x));}
class String {
  std::string s_;
 public:
  String()=default;
  String(const char* s):s_(s?s:""){}
  String(const std::string& s):s_(s){}
  String(char c):s_(1,c){}
  template<class T,typename std::enable_if<std::is_integral<T>::value,int>::type=0>
  String(T v):s_(std::to_string(v)){}
  template<class T,typename std::enable_if<std::is_integral<T>::value,int>::type=0>
  String(T v,unsigned int base){char b[128];if(base==HEX)snprintf(b,sizeof b,"%X",unsigned(v));else snprintf(b,sizeof b,"%lld",static_cast<long long>(v));s_=b;}
  String(double v,unsigned int decimals=2){char b[128];snprintf(b,sizeof b,"%.*f",int(decimals),v);s_=b;}
  String(float v,unsigned int decimals=2):String(double(v),decimals){}
  const char* c_str()const{return s_.c_str();}
  size_t length()const{return s_.size();}
  void remove(size_t at){s_.erase(at);}
  char operator[](size_t i)const{return s_[i];}
  int indexOf(char c,size_t start=0)const{auto p=s_.find(c,start);return p==std::string::npos?-1:int(p);}
  String substring(size_t start,size_t end=std::string::npos)const{return s_.substr(start,end==std::string::npos?end:end-start);}
  String& operator+=(const String& b){s_+=b.s_;return *this;}
  friend String operator+(const String& a,const String& b){return a.s_+b.s_;}
  friend bool operator==(const String& a,const String& b){return a.s_==b.s_;}
  friend bool operator!=(const String& a,const String& b){return !(a==b);}
};
struct PreviewSerial {explicit operator bool() const{return false;} template<class... T> void printf(const char*,T...){} };
inline PreviewSerial Serial;
inline uint32_t preview_tone_hz=0;
inline uint8_t preview_tone_duty=0;
inline void ledcSetup(uint8_t,uint32_t,uint8_t){}
inline void ledcAttachPin(int,uint8_t){}
inline uint32_t ledcWriteTone(uint8_t,uint32_t frequency){preview_tone_hz=frequency;return frequency;}
inline void ledcWrite(uint8_t,uint32_t duty){preview_tone_duty=uint8_t(duty);}
