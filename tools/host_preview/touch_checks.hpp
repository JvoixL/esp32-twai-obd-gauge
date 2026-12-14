#pragma once
#include "touch_input.hpp"
void checkTouch(){
  TouchInput input;assert(input.begin());
  auto poll=[&](uint32_t elapsed){preview_now+=elapsed;return input.poll();};
  TouchDrvCSTXXX::home=true;assert(poll(8).gesture==TouchGesture::kBack);
  for(int i=0;i<200;++i)assert(poll(8).gesture==TouchGesture::kNone);
  TouchDrvCSTXXX::home=false;assert(poll(260).gesture==TouchGesture::kNone);
  input.setFlip(true);TouchDrvCSTXXX::home=true;assert(poll(8).gesture==TouchGesture::kBack);
  TouchDrvCSTXXX::home=false;poll(260);
  input.setRequireLongBack(true);TouchDrvCSTXXX::home=true;assert(poll(8).gesture==TouchGesture::kNone);
  for(int i=0;i<99;++i)assert(poll(8).gesture==TouchGesture::kNone);assert(poll(8).gesture==TouchGesture::kBack);
  assert(poll(100).gesture==TouchGesture::kNone);TouchDrvCSTXXX::home=false;poll(260);input.setRequireLongBack(false);
  // A Home event cancels an unfinished on-screen gesture: no phantom tap/swipe.
  TouchDrvCSTXXX::point=true;assert(poll(8).gesture==TouchGesture::kNone);
  TouchDrvCSTXXX::home=true;assert(poll(8).gesture==TouchGesture::kBack);
  TouchDrvCSTXXX::home=TouchDrvCSTXXX::point=false;assert(poll(8).gesture==TouchGesture::kNone);poll(260);
  // Holding the visible screen no longer returns, and releasing is not a tap.
  input.setFlip(false);TouchDrvCSTXXX::point=true;poll(8);
  assert(poll(1100).gesture==TouchGesture::kNone);assert(poll(2100).gesture==TouchGesture::kNone);
  TouchDrvCSTXXX::point=false;assert(poll(8).gesture==TouchGesture::kNone);
  TouchDrvCSTXXX::point=true;poll(8);TouchDrvCSTXXX::point=false;
  auto tap=poll(50);assert(tap.gesture==TouchGesture::kTap&&tap.x==100&&tap.y==80);
  // Small contact jitter must remain a tap. The old 10 px drag threshold
  // swallowed real-world double taps even though tap tolerance is 25 px.
  TouchDrvCSTXXX::point=true;TouchDrvCSTXXX::x=100;TouchDrvCSTXXX::y=80;poll(8);
  TouchDrvCSTXXX::y=98;assert(poll(16).gesture==TouchGesture::kNone);
  TouchDrvCSTXXX::point=false;tap=poll(8);
  assert(tap.gesture==TouchGesture::kTap&&tap.x==100&&tap.y==98);
  TouchDrvCSTXXX::point=true;TouchDrvCSTXXX::x=200;poll(8);TouchDrvCSTXXX::x=100;poll(100);
  TouchDrvCSTXXX::point=false;assert(poll(8).gesture==TouchGesture::kSwipeLeft);
  TouchDrvCSTXXX::point=true;TouchDrvCSTXXX::x=120;TouchDrvCSTXXX::y=170;poll(8);
  TouchDrvCSTXXX::y=110;auto drag=poll(16);assert(drag.gesture==TouchGesture::kDragVertical&&drag.delta_y==-60);
  TouchDrvCSTXXX::y=80;drag=poll(16);assert(drag.gesture==TouchGesture::kDragVertical&&drag.delta_y==-30);
  TouchDrvCSTXXX::point=false;assert(poll(8).gesture==TouchGesture::kDragEnd);
  input.setEnabled(false);TouchDrvCSTXXX::home=true;assert(poll(260).gesture==TouchGesture::kNone);
  TouchDrvCSTXXX::home=false;TouchDrvCSTXXX::point=true;poll(8);
  assert(poll(2990).gesture==TouchGesture::kNone);assert(poll(10).gesture==TouchGesture::kRecover);
  assert(poll(1000).gesture==TouchGesture::kNone);TouchDrvCSTXXX::point=false;assert(poll(8).gesture==TouchGesture::kNone);
  printf("Touch: Home debounce / flip / gesture cancellation / jitter-safe tap / swipe-drag / disabled recovery passed\n");
}
