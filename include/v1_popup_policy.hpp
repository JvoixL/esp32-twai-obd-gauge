#pragma once
#include <stdint.h>

class V1PopupPolicy {
 public:
  void reset(){*this=V1PopupPolicy{};}
  void dismiss(uint32_t now){hidden_=true;hidden_at_=now;alert_cleared_=clear_pending_=false;}
  bool suppressed(uint32_t now) const{return hidden_&&(!alert_cleared_||uint32_t(now-hidden_at_)<60000);}
  bool show(bool alert,uint32_t now){
    if(!alert){
      if(!clear_pending_){clear_pending_=true;clear_at_=now;}
      if(uint32_t(now-clear_at_)>=3000)alert_cleared_=true;
      return false;
    }
    clear_pending_=false;
    if(hidden_&&alert_cleared_&&uint32_t(now-hidden_at_)>=60000)hidden_=false;
    return !hidden_;
  }
 private:
  uint32_t hidden_at_=0,clear_at_=0;
  bool hidden_=false,alert_cleared_=true,clear_pending_=false;
};
