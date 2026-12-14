#include "touch_input.hpp"

#include "board_pins.hpp"

bool TouchInput::begin() {
  driver_.setPins(board::kTouchReset, board::kTouchIrq);
  if (!driver_.begin(Wire, board::kTouchAddress, board::kTouchSda,
                     board::kTouchScl)) {
    return false;
  }
  // SensorLib mirrors after swapping axes, so use landscape pixel bounds.
  driver_.setMaxCoordinates(profile::kWidth - 1, profile::kHeight - 1);
  driver_.setSwapXY(true);
  driver_.setMirrorXY(false, true);
  driver_.setHomeButtonCallback(homeCallback,this);
  online_=true;
  return true;
}

void TouchInput::homeCallback(void* user_data) {
  // SensorLib invokes this synchronously inside getPoint(), not from an ISR.
  static_cast<TouchInput*>(user_data)->home_seen_=true;
}

TouchEvent TouchInput::poll() {
  TouchEvent event;
  if(!online_ || millis()-last_poll_<8)return event;
  last_poll_=millis();
  int16_t x[5] = {};
  int16_t y[5] = {};
  home_seen_=false;
  const uint8_t count = driver_.getPoint(x, y, driver_.getSupportTouchPoint());
  if(home_seen_){
    // Repeated Home reports must not navigate through several menu levels.
    const bool new_press=!home_latched_||millis()-home_report_at_>=250;
    if(new_press){home_started_at_=millis();home_long_sent_=false;}
    home_latched_=true;home_report_at_=millis();
    pressed_=false;hold_sent_=false;vertical_drag_=false;
    if(enabled_&&!require_long_back_&&new_press)event.gesture=TouchGesture::kBack;
    else if(enabled_&&require_long_back_&&!home_long_sent_&&millis()-home_started_at_>=800){home_long_sent_=true;event.gesture=TouchGesture::kBack;}
    return event;
  }
  if(home_latched_&&millis()-home_report_at_>=250){home_latched_=false;home_long_sent_=false;}
  if(count&&flip_){x[0]=profile::kWidth-1-x[0];y[0]=profile::kHeight-1-y[0];}
  if (count) {
    if (!pressed_) {
      pressed_ = true;hold_sent_=false;vertical_drag_=false;
      start_x_ = last_x_ = x[0];
      start_y_ = last_y_ = reported_y_ = y[0];
      started_at_ = millis();
    } else {
      last_x_ = x[0];
      last_y_ = y[0];
    }
    const int16_t total_x=last_x_-start_x_,total_y=last_y_-start_y_;
    // Keep the drag threshold aligned with the tap tolerance. Previously a
    // 10..24 px finger wobble became a drag even though that same movement is
    // intentionally accepted as a tap below, making double taps unreliable.
    if(enabled_&&!vertical_drag_&&abs(total_y)>=25&&abs(total_y)>abs(total_x))vertical_drag_=true;
    if(enabled_&&vertical_drag_&&last_y_!=reported_y_){
      event.gesture=TouchGesture::kDragVertical;event.x=last_x_;event.y=last_y_;
      event.delta_y=last_y_-reported_y_;reported_y_=last_y_;return event;
    }
    if(!enabled_&&!hold_sent_ && abs(last_x_-start_x_)<25 && abs(last_y_-start_y_)<25 && millis()-started_at_>=3000){hold_sent_=true;event.gesture=TouchGesture::kRecover;}
    return event;
  }

  if (!pressed_) return event;
  pressed_ = false;
  if (!enabled_ || hold_sent_) return event;

  if(vertical_drag_){vertical_drag_=false;event.gesture=TouchGesture::kDragEnd;
    event.x=last_x_;event.y=last_y_;return event;}

  const int16_t dx = last_x_ - start_x_;
  const int16_t dy = last_y_ - start_y_;
  if (abs(dx) >= 55 && abs(dx) > abs(dy) * 2) {
    event.gesture = dx < 0 ? TouchGesture::kSwipeLeft
                           : TouchGesture::kSwipeRight;
  } else if (millis() - started_at_ < 700 && abs(dx) < 25 && abs(dy) < 25) {
    event.gesture = TouchGesture::kTap;
    event.x = last_x_;
    event.y = last_y_;
  }
  return event;
}
