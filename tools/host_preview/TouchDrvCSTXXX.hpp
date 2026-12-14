#pragma once
#include "Arduino.h"
// Replace only the touch controller for host checks; compile production TouchInput.
inline int Wire=0;
class TouchDrvCSTXXX {
 public:
  inline static bool home=false,point=false;
  inline static int16_t x=100,y=80;
  void setPins(int,int){}
  bool begin(int&,uint8_t,int,int){return true;}
  void setMaxCoordinates(int,int){}
  void setSwapXY(bool){}
  void setMirrorXY(bool,bool){}
  void setHomeButtonCallback(void(*cb)(void*),void* data){callback_=cb;user_=data;}
  uint8_t getSupportTouchPoint(){return 5;}
  uint8_t getPoint(int16_t* xs,int16_t* ys,uint8_t){
    if(home){callback_(user_);return 0;}
    if(point){xs[0]=x;ys[0]=y;return 1;}return 0;
  }
 private:
  void(*callback_)(void*)=nullptr;
  void* user_=nullptr;
};
