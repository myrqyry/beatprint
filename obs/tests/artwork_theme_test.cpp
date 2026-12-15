#include "artwork_theme.hpp"
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
int main(){
  check(smoothstep(0)==0 && smoothstep(1)==1 && smoothstep(.25)==.15625,"smoothstep endpoints and easing");
  auto red=to_oklab(0xff0000ff);
  check(std::abs(red.l-.627955)<.00001 && std::abs(red.a-.224863)<.00001 && std::abs(red.b-.125846)<.00001,"OKLab reference red");
  for(uint32_t c:{0xff000000u,0xffffffffu,0xff0000ffu,0xff00ff00u,0xffff0000u,0xffc864dcu}){
    check(from_oklab(to_oklab(c))==c,"sRGB roundtrip");
    check(mix_oklab(c,0xffedecabu,0)==c && mix_oklab(0xffedecabu,c,1)==c,"exact blend endpoints");
  }
  check(mix_oklab(0xff000000,0xffffffff,.5)==0xff636363,"perceptual grayscale midpoint");
  for(int r=0;r<256;r+=17)for(int g=0;g<256;g+=17)for(int b=0;b<256;b+=17){
    auto c=0xff000000u|uint32_t(r)|(uint32_t(g)<<8)|(uint32_t(b)<<16);
    check(contrast_ratio(c,contrast_ink(c))>=4.58,"black or white guaranteed contrast");
    auto p=make_artwork_palette(c,c);
    check(contrast_ratio(p.surface,p.text)>=4.58 && contrast_ratio(p.secondary,p.text)>=4.5,"tonal surface text contrast");
    check(contrast_ratio(p.surface,p.highlight)>=3,"highlight contrast");
  }
  auto p=make_artwork_palette(0xff6428dc,0xffe0c040);
  check(p.surface!=p.secondary && p.accent!=p.highlight && p.text!=p.surface,"distinct semantic tones");
  check(to_oklab(p.surface).l<to_oklab(p.secondary).l,"ordered surfaces");
  std::cout<<"OKLab, gamut, tonal roles, contrast and smoothstep PASS\n";
}
