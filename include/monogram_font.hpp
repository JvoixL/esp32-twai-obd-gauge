#pragma once
#include <stdint.h>
// Monogram by datagoblin, CC0: https://datagoblin.itch.io/monogram
// LSB-first bitmap transcription from luizbills/font-monogram (public domain).
// Seven visible rows, six-pixel advance. No smoothing or anisotropic scaling.
namespace pixel_gauge {
struct MonoGlyph {char code;uint8_t rows[7];};
static const MonoGlyph monogram[]={
 {'0',{14,17,25,21,19,17,14}}, {'1',{4,6,4,4,4,4,31}},
 {'2',{14,17,16,8,4,2,31}}, {'3',{14,17,16,12,16,17,14}},
 {'4',{18,18,17,31,16,16,16}}, {'5',{31,1,15,16,16,17,14}},
 {'6',{14,1,1,15,17,17,14}}, {'7',{31,16,16,8,4,4,4}},
 {'8',{14,17,17,14,17,17,14}}, {'9',{14,17,17,30,16,17,14}},
 {'A',{14,17,17,17,31,17,17}}, {'B',{15,17,17,15,17,17,15}},
 {'C',{14,17,1,1,1,17,14}}, {'D',{15,17,17,17,17,17,15}},
 {'E',{31,1,1,15,1,1,31}}, {'F',{31,1,1,15,1,1,1}},
 {'G',{14,17,1,29,17,17,14}}, {'H',{17,17,17,31,17,17,17}},
 {'I',{31,4,4,4,4,4,31}}, {'J',{16,16,16,16,17,17,14}},
 {'K',{17,9,5,3,5,9,17}}, {'L',{1,1,1,1,1,1,31}},
 {'M',{17,27,21,17,17,17,17}}, {'N',{17,17,19,21,25,17,17}},
 {'O',{14,17,17,17,17,17,14}}, {'P',{15,17,17,15,1,1,1}},
 {'Q',{14,17,17,17,17,17,14}}, {'R',{15,17,17,15,17,17,17}},
 {'S',{14,17,1,14,16,17,14}}, {'T',{31,4,4,4,4,4,4}},
 {'U',{17,17,17,17,17,17,14}}, {'V',{17,17,17,17,10,10,4}},
 {'W',{17,17,17,17,21,27,17}}, {'X',{17,17,10,4,10,17,17}},
 {'Y',{17,17,10,4,4,4,4}}, {'Z',{31,16,8,4,2,1,31}},
 {'k',{1,1,17,9,7,9,17}}, {'m',{0,0,15,21,21,21,21}},
 {'h',{1,1,15,17,17,17,17}}, {'b',{1,1,15,17,17,17,15}},
 {'a',{0,0,30,17,17,17,30}}, {'r',{0,0,13,19,1,1,1}},
 {'n',{0,0,15,17,17,17,17}}, {'i',{4,0,6,4,4,4,31}},
 {'/',{16,16,8,4,2,1,1}}, {'%',{17,17,8,4,2,17,17}},
 {'.',{0,0,0,0,0,4,4}}, {'-',{0,0,0,31,0,0,0}},
 {':',{0,4,4,0,0,4,4}}, {'\'',{4,4,4,0,0,0,0}},
 {'"',{10,10,10,0,0,0,0}}, {' ',{0,0,0,0,0,0,0}},
 // Degree symbol from the approved preview, addressed as '~' after UTF-8 decoding.
 {'~',{6,9,9,6,0,0,0}}
};
inline const MonoGlyph* monoGlyph(char c){
 for(const auto& g:monogram)if(g.code==c)return &g;
 if(c>='a'&&c<='z')return monoGlyph(c-32);
 return nullptr;
}
inline int monoScale(int height){return std::max(1,height/7);}
inline char monoNext(const char*& p){
 if(uint8_t(p[0])==0xC2&&uint8_t(p[1])==0xB0){p+=2;return '~';}
 return *p++;
}
inline int monoWidth(const char* text,int height){
 int n=0;while(*text){monoNext(text);++n;}return n?(6*n-1)*monoScale(height):0;
}
template<class Canvas> void monoText(Canvas& s,const char* text,int x,int y,int height,uint16_t color){
 const int scale=monoScale(height);
 while(*text){const auto* g=monoGlyph(monoNext(text));
  if(g)for(int r=0;r<7;++r)for(int c=0;c<5;++c)if(g->rows[r]&(1<<c))
   s.fillRect(x+c*scale,y+r*scale,scale,scale,color);
  x+=6*scale;
 }
}
} // namespace pixel_gauge
