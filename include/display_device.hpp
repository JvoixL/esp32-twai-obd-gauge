#pragma once

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

#include "board_pins.hpp"

class DisplayDevice final : public lgfx::LGFX_Device {
 public:
  DisplayDevice() {
    {
      auto cfg = bus_.config();
      // The 8-bit parallel panel transfer is the largest fixed cost in every
      // animated frame. 30 MHz remains below the ST7796 write-cycle limit and
      // cuts a 480x222 full-frame push without changing the render cadence.
      cfg.freq_write = 30000000;
      cfg.pin_wr = board::kDisplayWrite;
      cfg.pin_rd = -1;
      cfg.pin_rs = board::kDisplayDc;
      cfg.pin_d0 = board::kDisplayD0;
      cfg.pin_d1 = board::kDisplayD1;
      cfg.pin_d2 = board::kDisplayD2;
      cfg.pin_d3 = board::kDisplayD3;
      cfg.pin_d4 = board::kDisplayD4;
      cfg.pin_d5 = board::kDisplayD5;
      cfg.pin_d6 = board::kDisplayD6;
      cfg.pin_d7 = board::kDisplayD7;
      bus_.config(cfg);
      panel_.setBus(&bus_);
    }
    {
      auto cfg = panel_.config();
      cfg.pin_cs = board::kDisplayCs;
      cfg.pin_rst = board::kDisplayReset;
      cfg.pin_busy = -1;
      cfg.memory_width = 320;
      cfg.memory_height = 480;
      cfg.panel_width = 222;
      cfg.panel_height = 480;
      cfg.offset_x = 49;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.readable = false;
      cfg.invert = true;
      cfg.rgb_order = false;  // BGR panel.
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      panel_.config(cfg);
    }
    setPanel(&panel_);
  }

  void enableTearingSync() {
    pinMode(board::kDisplayTe,INPUT);te_edges_=0;
    attachInterruptArg(board::kDisplayTe,teInterrupt,this,RISING);
    startWrite();writeCommand(0x35);writeData(0x00);endWrite();
    delay(40);te_enabled_=te_edges_>0;
  }
  void waitForTearingSync(uint32_t timeout_us=20000) {
    if(!te_enabled_)return;const uint32_t edge=te_edges_,started=micros();
    while(te_edges_==edge&&micros()-started<timeout_us)delayMicroseconds(40);
    if(te_edges_==edge)++te_timeouts_;
  }
  bool tearingSyncEnabled() const {return te_enabled_;}
  uint32_t tearingSyncTimeouts() const {return te_timeouts_;}

 private:
  static void IRAM_ATTR teInterrupt(void* arg){++static_cast<DisplayDevice*>(arg)->te_edges_;}
  volatile uint32_t te_edges_=0;
  bool te_enabled_=false;
  uint32_t te_timeouts_=0;
  lgfx::Bus_Parallel8 bus_;
  lgfx::Panel_ST7796 panel_;
};
