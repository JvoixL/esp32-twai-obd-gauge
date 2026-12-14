#include "settings_menu.hpp"
#include "color_contrast.hpp"
#include "display_profile.hpp"
#include "ui_fonts.hpp"
#include <algorithm>

int SettingsMenu::paletteCount() const {
  const int n=model_.data.palette_count;return n==10||n==30?n:0;
}
void SettingsMenu::choosePalette(){
  const int n=paletteCount();palette_cursor_=constrain(palette_cursor_,0,n+1);
  if(palette_cursor_==n+1){
    if(model_.data.palette_busy||model_.request_palette)return;
    model_.request_palette=true;model_.notice="正在读取原车色板";return;
  }
  auto previous=model_.config;
  if(palette_cursor_<n){model_.config.palette_slot=palette_cursor_+1;model_.config.bar_color=model_.data.palette[palette_cursor_];}
  else {
    const uint16_t colors[]={0x147F,0x07E0,0xF800,0xFD20,0xFFFF,0xF81F,0x07FF};int at=-1;
    for(int i=0;i<7;++i)if(model_.config.bar_color==colors[i])at=i;
    model_.config.palette_slot=0;model_.config.bar_color=colors[(at+1)%7];
  }
  if(!model_.save()){model_.config=previous;return;}
  model_.notice="颜色已保存";
}
void SettingsMenu::tapPalette(int x,int y){
  const int w=profile::kWidth,h=profile::kHeight,n=paletteCount();
  if(y<35&&x<90){back();return;}
  if(y>=38&&y<71){palette_cursor_=x<w/2?n:n+1;choosePalette();return;}
  if(!n||x<10||x>=w-10||y<77||y>=h-4)return;
  const int cols=n==30?10:5,rows=n/cols,cw=(w-20)/cols,ch=(h-81)/rows;
  const int col=(x-10)/cw,row=(y-77)/ch;
  if(col>=cols||row>=rows||(x-10)%cw>=cw-5||(y-77)%ch>=ch-5)return;
  palette_cursor_=row*cols+col;choosePalette();
}
void SettingsMenu::drawPalette(lgfx::LGFX_Sprite& s){
  const int w=s.width(),h=s.height(),n=paletteCount();palette_cursor_=constrain(palette_cursor_,0,n+1);
  s.fillScreen(0x1082);s.setFont(&ui_fonts::chinese);s.setTextColor(TFT_WHITE,0x1082);s.setTextDatum(lgfx::textdatum_t::top_left);
  s.drawString("‹  Bar 颜色",10,6);s.setTextDatum(lgfx::textdatum_t::top_right);s.setFont(&ui_fonts::caption);s.setTextColor(0xBDF7,0x1082);
  s.drawString(model_.data.palette_busy||model_.request_palette?"读取中...":String("原车色板 ")+n+" 色",w-10,8);
  const char* actions[]={"内置颜色","读取原车色板"};for(int i=0;i<2;++i){const bool selected=palette_cursor_==n+i;
    s.fillRoundRect(7+i*w/2,38,w/2-14,33,6,selected?model_.config.bar_color:0x18C3);if(selected)s.drawRoundRect(7+i*w/2,38,w/2-14,33,6,TFT_WHITE);
    const uint16_t card=selected?model_.config.bar_color:0x18C3;s.setFont(&ui_fonts::chinese);s.setTextDatum(lgfx::textdatum_t::middle_center);s.setTextColor(textOnRgb565(card),card);s.drawString(actions[i],w/4+i*w/2,54);
  }
  if(n){
    const int cols=n==30?10:5,rows=n/cols,cw=(w-20)/cols,ch=(h-81)/rows;
    for(int i=0;i<n;++i){
      const int x=10+(i%cols)*cw,y=77+(i/cols)*ch;const uint16_t color=model_.data.palette[i];
      s.fillRoundRect(x,y,cw-5,ch-5,4,color);
      if(i==palette_cursor_){s.drawRoundRect(x-2,y-2,cw-1,ch-1,5,TFT_BLACK);s.drawRoundRect(x-1,y-1,cw-3,ch-3,4,TFT_WHITE);}
      if(model_.config.palette_slot==i+1&&model_.config.bar_color==color){
        // A double contrast check remains visible on white, black and saturated colors.
        const int cx=x+(cw-5)/2,cy=y+(ch-5)/2;
        s.drawWideLine(cx-7,cy,cx-2,cy+5,2.4f,TFT_BLACK);s.drawWideLine(cx-2,cy+5,cx+8,cy-6,2.4f,TFT_BLACK);
        s.drawWideLine(cx-7,cy,cx-2,cy+5,1.0f,TFT_WHITE);s.drawWideLine(cx-2,cy+5,cx+8,cy-6,1.0f,TFT_WHITE);
      }
    }
  }else{s.setFont(&ui_fonts::chinese);s.setTextColor(0xBDF7,0x1082);s.setTextDatum(lgfx::textdatum_t::middle_center);s.drawString("尚未读取原车色板",w/2,118);s.drawString("停车后点击“读取原车色板”",w/2,151);}
}
