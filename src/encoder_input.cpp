#include "encoder_input.hpp"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"

namespace {

constexpr uint32_t kButtonDebounceMs = 12;

}  // namespace

EncoderInput::EncoderInput(int pin_a, int pin_b, int pin_button)
    : pin_a_(pin_a), pin_b_(pin_b), pin_button_(pin_button) {}

void EncoderInput::begin() {
  pinMode(pin_a_, INPUT_PULLUP);
  pinMode(pin_b_, INPUT_PULLUP);
  pinMode(pin_button_, INPUT_PULLUP);

  decoder_.state=readPins();
  queued_button_ = digitalRead(pin_button_);
  stable_button_ = queued_button_;
  queued_button_at_ = millis();
  attachInterruptArg(pin_a_,edge,this,CHANGE);
  attachInterruptArg(pin_b_,edge,this,CHANGE);
  attachInterruptArg(pin_button_,buttonEdge,this,CHANGE);
}

uint8_t IRAM_ATTR EncoderInput::readPins() const {
  return (gpio_ll_get_level(&GPIO,static_cast<gpio_num_t>(pin_a_))<<1)|gpio_ll_get_level(&GPIO,static_cast<gpio_num_t>(pin_b_));
}
void IRAM_ATTR EncoderInput::edge(void* arg){
  auto* self=static_cast<EncoderInput*>(arg);
  portENTER_CRITICAL_ISR(&self->mux_);
  const int8_t step=self->decoder_.feed(self->readPins());
  if(step){self->speed_.feed(step,micros());if((step>0&&self->pending_<127)||(step<0&&self->pending_>-127))self->pending_+=step;else ++self->overflow_;}
  portEXIT_CRITICAL_ISR(&self->mux_);
}
void IRAM_ATTR EncoderInput::buttonEdge(void* arg){
  auto* self=static_cast<EncoderInput*>(arg);
  const bool released=gpio_ll_get_level(&GPIO,static_cast<gpio_num_t>(self->pin_button_));
  const uint32_t at=micros()/1000;
  portENTER_CRITICAL_ISR(&self->mux_);
  const uint8_t next=(self->button_head_+1)&15;
  if(released!=self->queued_button_&&uint32_t(at-self->queued_button_at_)>=kButtonDebounceMs&&next!=self->button_tail_){
    self->button_edges_[self->button_head_]={at,released};
    self->button_head_=next;self->queued_button_=released;self->queued_button_at_=at;
  }
  portEXIT_CRITICAL_ISR(&self->mux_);
}
int8_t EncoderInput::pollRotation(){
  portENTER_CRITICAL(&mux_);
  const int8_t step=pending_>0?1:pending_<0?-1:0;pending_-=step;
  portEXIT_CRITICAL(&mux_);return step;
}
EncoderInput::Status EncoderInput::status(){
  portENTER_CRITICAL(&mux_);Status out={decoder_,pending_,overflow_,readPins()};portEXIT_CRITICAL(&mux_);return out;
}
void EncoderInput::setPhases(uint8_t phases){
  if(phases!=2&&phases!=4)return;
  portENTER_CRITICAL(&mux_);if(decoder_.phases!=phases){decoder_.phases=phases;decoder_.partial=0;decoder_.state=readPins();pending_=0;speed_=EncoderSpeed{};}portEXIT_CRITICAL(&mux_);
}
uint8_t EncoderInput::multiplier(){portENTER_CRITICAL(&mux_);const uint8_t g=micros()-speed_.last<150000?speed_.gain:1;portEXIT_CRITICAL(&mux_);return g;}
void EncoderInput::resetDiagnostics(){
  portENTER_CRITICAL(&mux_);const uint8_t phases=decoder_.phases;decoder_=EncoderDecoder{};decoder_.phases=phases;decoder_.state=readPins();pending_=0;overflow_=0;portEXIT_CRITICAL(&mux_);
}

uint8_t EncoderInput::pollButton() {
  for(uint8_t i=0;i<16;++i){
    ButtonEdge event{};bool available=false;
    portENTER_CRITICAL(&mux_);
    if(button_tail_!=button_head_){event=button_edges_[button_tail_];button_tail_=(button_tail_+1)&15;available=true;}
    portEXIT_CRITICAL(&mux_);
    if(!available){
      // Recover a final level change that landed inside the debounce window
      // and therefore produced no queued edge.
      const bool released=digitalRead(pin_button_);
      const uint32_t now=millis();
      portENTER_CRITICAL(&mux_);
      if(button_tail_==button_head_&&released!=queued_button_&&
         uint32_t(now-queued_button_at_)>=kButtonDebounceMs){
        event={now,released};queued_button_=released;queued_button_at_=now;available=true;
      }
      portEXIT_CRITICAL(&mux_);
      if(!available)break;
    }
    stable_button_=event.released;
    if(!event.released){pressed_at_=event.at;long_sent_=false;button_event_at_=event.at;return 3;}
    else if(!long_sent_){
      button_event_at_=event.at;
      if(uint32_t(event.at-pressed_at_)>=1000){long_sent_=true;return 2;}
      return 1;
    }
  }
  if(!stable_button_&&!long_sent_&&millis()-pressed_at_>=1000){
    long_sent_=true;button_event_at_=millis();return 2;
  }
  return 0;
}
