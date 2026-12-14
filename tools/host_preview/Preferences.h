#pragma once
#include <cstddef>
#include <map>
#include <string>
#include <vector>
#include <cstring>
#include <algorithm>
class Preferences {
  std::string scope_;
 public:
  inline static std::map<std::string,std::vector<unsigned char>> storage;
  bool begin(const char* scope,bool){scope_=scope;return true;}
  size_t getBytesLength(const char* key){return storage[scope_+key].size();}
  size_t getBytes(const char* key,void* out,size_t n){const auto& v=storage[scope_+key];n=std::min(n,v.size());if(n)memcpy(out,v.data(),n);return n;}
  size_t putBytes(const char* key,const void* bytes,size_t n){auto p=static_cast<const unsigned char*>(bytes);storage[scope_+key]={p,p+n};return n;}
  unsigned char getUChar(const char* key,unsigned char v){const auto& data=storage[scope_+key];return data.size()==1?data[0]:v;}
  size_t putUChar(const char* key,unsigned char v){storage[scope_+key]={v};return 1;}
};
