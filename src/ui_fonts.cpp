#include "ui_fonts.hpp"
#include <algorithm>

namespace ui_fonts {
const Glyph* Font::find(uint16_t code) const {
  unsigned lo=0,hi=count_;
  while(lo<hi){unsigned mid=(lo+hi)/2;if(glyphs_[mid].code<code)lo=mid+1;else hi=mid;}
  return lo<count_&&glyphs_[lo].code==code?glyphs_+lo:nullptr;
}
void Font::getDefaultMetric(lgfx::FontMetrics* m) const {
  *m={int16_t(height_/2),int16_t(height_/2),0,int16_t(height_),int16_t(height_),0,int16_t(baseline_)};
}
bool Font::updateFontMetric(lgfx::FontMetrics* m,uint16_t code) const {
  const auto* g=find(code);if(!g)g=find('?');
  m->x_offset=0;m->width=g?std::max(int(g->advance),int(g->x+g->width)):height_/2;m->x_advance=g?g->advance:height_/2;
  return g!=nullptr;
}
bool Font::inkBounds(const char* text, int& top, int& bottom) const {
  bool found=false;
  for(const unsigned char* p=reinterpret_cast<const unsigned char*>(text);*p;++p){
    const auto* glyph=find(*p);
    if(!glyph)continue;
    if(!found){top=glyph->y;bottom=glyph->y+glyph->height;found=true;}
    else{top=std::min(top,int(glyph->y));bottom=std::max(bottom,int(glyph->y+glyph->height));}
  }
  return found;
}
size_t Font::drawChar(lgfx::LGFXBase* gfx,int32_t x,int32_t y,uint16_t code,
                     const lgfx::TextStyle* style,lgfx::FontMetrics*,int32_t& filled_x) const {
  const auto* g=find(code);if(!g)g=find('?');if(!g)return height_/2;
  // All sizes are baked, never enlarged from a smaller bitmap. Blend against
  // the existing sprite so glyph edges remain clean across a bar's fill edge.
  const bool opaque=style->fore_rgb888!=style->back_rgb888;
  if(opaque){
    gfx->fillRect(x,y,g->advance,height_,style->back_rgb888);filled_x=x+g->advance;
    gfx->pushGrayscaleImage(x+g->x,y+g->y,g->width,g->height,
                            alpha_+g->offset,lgfx::grayscale_8bit,
                            style->fore_rgb888,style->back_rgb888);
    return g->advance;
  }
  gfx->startWrite();
  for(int yy=0;yy<g->height;++yy){
    int xx=0;
    while(xx<g->width){
      const uint8_t a=pgm_read_byte(alpha_+g->offset+yy*g->width+xx);
      const int start=xx++;while(xx<g->width&&pgm_read_byte(alpha_+g->offset+yy*g->width+xx)==a)++xx;
      if(a==255)gfx->fillRect(x+g->x+start,y+g->y+yy,xx-start,1,style->fore_rgb888);
      else if(a)gfx->fillRectAlpha(x+g->x+start,y+g->y+yy,xx-start,1,a,style->fore_rgb888);
    }
  }
  gfx->endWrite();return g->advance;
}
}
