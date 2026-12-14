#pragma once

#include <cassert>
#include "brightness_control.hpp"

void checkBrightnessControl(){
  AutoBrightness control;
  LiveValue source;
  assert(control.target(true,180,25,255,source)==180);
  source.set(44.635f,1000);
  const uint8_t night=control.target(true,180,25,255,source);
  assert(night>=42&&night<=44);
  // A missed 58xd response must not trigger the bright manual fallback.
  assert(control.target(true,180,25,255,source)==night);
  source.set(90.f,2000);
  const uint8_t rising=control.target(true,180,25,255,source);
  assert(rising>night&&rising<control.target(false,180,25,255,source));
  assert(control.target(true,180,25,255,source)>night);
  assert(aw9364StableLevel(26,15)==15);
  assert(aw9364StableLevel(29,15)==14);
  assert(aw9364StableLevel(26,14)==14);
  assert(aw9364StableLevel(22,14)==15);
  assert(aw9364StableLevel(255,0)==1);
  printf("Brightness: stale hold / sample filter / manual switch / 16-level hysteresis passed\n");
}
