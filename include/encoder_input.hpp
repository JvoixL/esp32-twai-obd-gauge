#pragma once

#include <Arduino.h>
#include "encoder_decoder.hpp"
#include "encoder_speed.hpp"

class EncoderInput {
 public:
  EncoderInput(int pin_a, int pin_b, int pin_button);

  void begin();
  int8_t pollRotation();
  uint8_t pollButton(); // 1: short release, 2: long hold, 3: press
  uint32_t buttonEventAt() const {return button_event_at_;}
  bool pollButtonPressed(){return pollButton()==1;}
  struct Status {EncoderDecoder decoder;int16_t pending;uint32_t overflow;uint8_t pins;};
  Status status();
  void setPhases(uint8_t phases);
  void resetDiagnostics();
  uint8_t multiplier();

 private:
  int pin_a_;
  int pin_b_;
  int pin_button_;
  static void IRAM_ATTR edge(void* arg);
  static void IRAM_ATTR buttonEdge(void* arg);
  uint8_t IRAM_ATTR readPins() const;
  portMUX_TYPE mux_=portMUX_INITIALIZER_UNLOCKED;
  EncoderDecoder decoder_;
  EncoderSpeed speed_;
  int16_t pending_=0;
  uint32_t overflow_=0;
  struct ButtonEdge {uint32_t at;bool released;};
  ButtonEdge button_edges_[16]{};
  volatile uint8_t button_head_=0,button_tail_=0;
  bool queued_button_=true,stable_button_=true;
  uint32_t queued_button_at_=0,pressed_at_=0,button_event_at_=0;
  bool long_sent_=false;
};

