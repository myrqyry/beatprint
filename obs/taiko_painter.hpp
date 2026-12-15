#pragma once
#include "taiko_geometry.hpp"
#include "draw_helpers.hpp"
#include "artwork_theme.hpp"
namespace jkps {
// Shared by the native key overlay and the Companion instrument.
inline void paint_split_taiko(cairo_t* c,double cx,double cy,double r,
    const std::array<uint32_t,4>& accents,const std::array<double,4>& strengths,
    uint32_t rim_idle=0xffc6c4bb){
  if(r<=2)return;
  constexpr double pi=3.141592653589793;
  constexpr uint32_t dark=0xff39302c,hide=0xffe5f0f7;
  const double inner=r*.70;
  cairo_save(c);
  cairo_new_path(c);cairo_arc(c,cx,cy,r,0,2*pi);rgba(c,dark);cairo_fill(c);
  for(size_t i=0;i<4;++i){
    const bool rim=taiko_rim(i);
    const double start=i<2?pi/2:-pi/2,end=start+pi;
    const double outer=rim?r-2:inner-1.5;
    if(outer<=0||(rim&&outer<=inner+1.5))continue;
    cairo_new_path(c);cairo_arc(c,cx,cy,outer,start,end);
    if(rim)cairo_arc_negative(c,cx,cy,inner+1.5,end,start);
    else cairo_line_to(c,cx,cy);
    cairo_close_path(c);
    rgba(c,mix_color(rim?rim_idle:hide,accents[i],std::clamp(strengths[i],0.,1.)));cairo_fill(c);
  }
  rgba(c,dark);cairo_set_line_width(c,1.5);
  cairo_move_to(c,cx,cy-r+1);cairo_line_to(c,cx,cy+r-1);cairo_stroke(c);
  cairo_restore(c);
}
}
