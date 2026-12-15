#pragma once
#include <cairo/cairo.h>
#include <pango/pangocairo.h>
#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include "text_cache.hpp"
namespace jkps {
inline void rgba(cairo_t* c,uint32_t v,double alpha=1){
  cairo_set_source_rgba(c,(v&255)/255.,((v>>8)&255)/255.,((v>>16)&255)/255.,((v>>24)&255)/255.*alpha);
}
inline void rounded(cairo_t* c,double x,double y,double w,double h,double r){
  constexpr double pi=3.141592653589793;
  r=std::min({r,w/2,h/2});
  if(r<=0){cairo_rectangle(c,x,y,w,h);return;}
  cairo_new_sub_path(c);
  cairo_arc(c,x+w-r,y+r,r,-pi/2,0);cairo_arc(c,x+w-r,y+h-r,r,0,pi/2);
  cairo_arc(c,x+r,y+h-r,r,pi/2,pi);cairo_arc(c,x+r,y+r,r,pi,3*pi/2);cairo_close_path(c);
}
inline void text(cairo_t* c,const std::string& s,double x,double y,int width,int px,uint32_t color,bool bold=false,const std::string& family="Sans",std::optional<uint32_t> backing={}){
  if(width<1)return;
  auto* cache=surface_text_cache(cairo_get_target(c));
  LayoutLease lease;
  if(cache)lease=cache->get(c,s,width,px,bold,family);
  else{auto* l=make_text_layout(c,s,width,px,bold,family);lease={l,OwnedLayout(l)};}
  auto* l=lease.layout;
  if(backing){
    PangoRectangle ext{};pango_layout_get_pixel_extents(l,&ext,nullptr);
    if(ext.width>0&&ext.height>0){
      const double left=std::max(x,x+ext.x-3.),right=std::min(x+width,x+ext.x+ext.width+3.);
      rgba(c,*backing);rounded(c,left,y+ext.y-2,right-left,ext.height+4,3);cairo_fill(c);
    }
  }
  rgba(c,color);cairo_move_to(c,x,y);pango_cairo_show_layout(c,l);

}
inline uint32_t mix_color(uint32_t a,uint32_t b,double t){
  t=std::clamp(t,0.,1.);uint32_t result=0;
  for(unsigned shift=0;shift<32;shift+=8){
    const double from=(a>>shift)&255,to=(b>>shift)&255;
    result|=static_cast<uint32_t>(from+(to-from)*t+.5)<<shift;
  }
  return result;
}
}
