"""Bake the small G-METER glyph set with 4x supersampled, 8-bit coverage.

Uses Chakra Petch and Noto Sans SC. Firmware receives only raster glyphs.
"""
from pathlib import Path
import os
from PIL import Image, ImageDraw, ImageFont

ROOT=Path(__file__).resolve().parents[1]
FONT_ROOT=ROOT/'fonts'
NOTO_CANDIDATES=[
    Path(os.environ['NOTO_SANS_SC_FONT']) if os.environ.get('NOTO_SANS_SC_FONT') else None,
    FONT_ROOT/'NotoSansSC-VF.ttf',
    Path('C:/Windows/Fonts/NotoSansSC-VF.ttf'),
]
NOTO_FONT=next((path for path in NOTO_CANDIDATES if path and path.exists()),None)
if NOTO_FONT is None:
    raise SystemExit('Noto Sans SC not found; set NOTO_SANS_SC_FONT to its TTF path')
ascii_chars=' -.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz°+/'
status='传感器离线已关闭声音干扰请静止校准数据过期'
out=['#pragma once','#include <Arduino.h>','namespace motion_fonts {',
     'struct Glyph {uint32_t code,offset; uint8_t width,height,advance; int8_t x,y;};',
     'struct Font {const Glyph* glyphs; const uint8_t* alpha; uint16_t count; uint8_t height;};']
for name,size,path,chars in [('small',16,'latin',ascii_chars),('label',20,'latin',ascii_chars),('value',28,'latin',ascii_chars),('angle',22,'latin',ascii_chars),('status',16,'noto',ascii_chars+status)]:
    font=ImageFont.truetype(str(FONT_ROOT/'ChakraPetch-Bold.ttf') if path=='latin' else str(NOTO_FONT),size*4)
    ascent,descent=font.getmetrics(); pixels=[];glyphs=[]
    for ch in sorted(set(chars),key=ord):
        box=font.getbbox(ch,anchor='ls');left=box[0]//4;top=(box[1]+ascent)//4
        width=max(1,(box[2]+3)//4-left);height=max(1,(box[3]+ascent+3)//4-top)
        im=Image.new('L',(width*4,height*4));ImageDraw.Draw(im).text((-left*4,ascent-top*4),ch,font=font,fill=255,anchor='ls')
        im=im.resize((width,height),Image.Resampling.LANCZOS)
        glyphs.append((ord(ch),len(pixels),width,height,round(font.getlength(ch)/4),left,top));pixels.extend(im.tobytes())
    out.append('const uint8_t '+name+'Alpha[] PROGMEM={')
    out.extend(','.join(map(str,pixels[i:i+32]))+',' for i in range(0,len(pixels),32));out.append('};')
    out.append('const Glyph '+name+'Glyphs[] PROGMEM={')
    out.extend('{'+','.join(map(str,g))+'},' for g in glyphs);out.append('};')
    out.append(f'const Font {name}={{{name}Glyphs,{name}Alpha,{len(glyphs)},{(ascent+descent+3)//4}}};')
out.append('}')
(ROOT/'include/motion_fonts.hpp').write_text('\n'.join(out)+'\n',encoding='utf-8')
print('Generated antialiased motion-page glyphs')
