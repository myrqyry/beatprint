#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace jkps {
// Packed colors follow OBS's AABBGGRR convention.
struct OKLab{double l,a,b;};
inline double smoothstep(double t){t=std::clamp(t,0.,1.);return t*t*(3-2*t);}
inline double srgb_linear(double x){return x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4);}
inline double linear_srgb(double x){x=std::clamp(x,0.,1.);return x<=.0031308?12.92*x:1.055*std::pow(x,1/2.4)-.055;}
inline std::array<double,3> linear_rgb(uint32_t c){
  return {srgb_linear((c&255)/255.),srgb_linear(((c>>8)&255)/255.),srgb_linear(((c>>16)&255)/255.)};
}
inline OKLab to_oklab(uint32_t c){
  auto [r,g,b]=linear_rgb(c);
  double l=std::cbrt(.4122214708*r+.5363325363*g+.0514459929*b);
  double m=std::cbrt(.2119034982*r+.6806995451*g+.1073969566*b);
  double s=std::cbrt(.0883024619*r+.2817188376*g+.6299787005*b);
  return {.2104542553*l+.7936177850*m-.0040720468*s,
    1.9779984951*l-2.4285922050*m+.4505937099*s,
    .0259040371*l+.7827717662*m-.8086757660*s};
}
inline std::array<double,3> oklab_linear(OKLab c){
  double l=c.l+.3963377774*c.a+.2158037573*c.b;
  double m=c.l-.1055613458*c.a-.0638541728*c.b;
  double s=c.l-.0894841775*c.a-1.2914855480*c.b;
  l=l*l*l;m=m*m*m;s=s*s*s;
  return {4.0767416621*l-3.3077115913*m+.2309699292*s,
    -1.2684380046*l+2.6097574011*m-.3413193965*s,
    -.0041960863*l-.7034186147*m+1.7076147010*s};
}
inline uint32_t from_oklab(OKLab c,uint8_t alpha=255){
  c.l=std::clamp(c.l,0.,1.);
  auto rgb=oklab_linear(c);
  auto in_gamut=[](const auto& v){return std::all_of(v.begin(),v.end(),[](double x){return x>=-1e-6&&x<=1+1e-6;});};
  // Reduce chroma at fixed lightness and hue rather than independently clipping channels.
  if(!in_gamut(rgb)){
    double lo=0,hi=1;
    for(int i=0;i<14;++i){
      double k=(lo+hi)/2;
      if(in_gamut(oklab_linear({c.l,c.a*k,c.b*k})))lo=k;else hi=k;
    }
    rgb=oklab_linear({c.l,c.a*lo,c.b*lo});
  }
  uint32_t out=uint32_t(alpha)<<24;
  for(unsigned i=0;i<3;++i)out|=uint32_t(std::lround(255*linear_srgb(rgb[i])))<<(8*i);
  return out;
}
inline uint32_t mix_oklab(uint32_t a,uint32_t b,double t){
  if(t<=0||a==b)return a;
  if(t>=1)return b;
  auto x=to_oklab(a),y=to_oklab(b);
  auto mix=[&](double p,double q){return p+(q-p)*t;};
  return from_oklab({mix(x.l,y.l),mix(x.a,y.a),mix(x.b,y.b)},
    uint8_t(std::lround(mix(a>>24,b>>24))));
}
inline double relative_luminance(uint32_t c){
  auto [r,g,b]=linear_rgb(c);return .2126*r+.7152*g+.0722*b;
}
inline double contrast_ratio(uint32_t a,uint32_t b){
  auto x=relative_luminance(a),y=relative_luminance(b);
  return (std::max(x,y)+.05)/(std::min(x,y)+.05);
}
inline uint32_t contrast_ink(uint32_t background){
  return relative_luminance(background)>=std::sqrt(.0525)-.05?0xff000000u:0xffffffffu;
}
inline uint32_t tonal_color(uint32_t c,double lightness,double chroma){
  auto lab=to_oklab(c);lab.l=lightness;lab.a*=chroma;lab.b*=chroma;return from_oklab(lab);
}
struct ArtworkPalette{
  uint32_t surface=0xff242424,secondary=0xff383838,accent=0xffcccccc,highlight=0xffdddddd,text=0xfff6f6f6;
  bool operator==(const ArtworkPalette&)const=default;
};
inline ArtworkPalette make_artwork_palette(uint32_t primary,uint32_t secondary){
  return {tonal_color(primary,.22,.30),tonal_color(secondary,.34,.42),
    tonal_color(primary,.72,.95),tonal_color(secondary,.84,.85),tonal_color(primary,.96,.10)};
}
}
