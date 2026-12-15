#pragma once
#include "overlay_model.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>
namespace jkps {
struct KeyAnimation {
  double scale=1.,ring_progress=0.,ring_alpha=0.;
  double stretch_x=1.,stretch_y=1.,offset_y=0.,rotation=0.,flash_alpha=0.,lane_alpha=0.;
};
inline bool press_pulse_animation(std::string_view kind){
  return kind=="ripple"||kind=="glow"||kind=="pop"||kind=="punch"||kind=="bounce"||
    kind=="wobble"||kind=="flash"||kind=="edge_pulse"||kind=="lane_strobe";
}
inline KeyAnimation scale_animation(KeyAnimation s,double intensity){
  intensity=std::clamp(intensity,0.,1.);
  s.scale=1+(s.scale-1)*intensity;
  s.stretch_x=1+(s.stretch_x-1)*intensity;s.stretch_y=1+(s.stretch_y-1)*intensity;
  s.offset_y*=intensity;s.rotation*=intensity;s.ring_alpha*=intensity;
  s.flash_alpha*=intensity;s.lane_alpha*=intensity;
  return s;
}
inline KeyAnimation animation_state(const Key& key,Time now,int duration,std::string_view kind){
  KeyAnimation state;
  duration=std::max(1,duration);
  auto progress=[&](Time from,double length){
    return std::clamp(double(now-from)/length,0.,1.);
  };
  if(kind=="ripple" || kind=="glow"){
    if(key.pressed_at>=0 && now>=key.pressed_at){
      double p=progress(key.pressed_at,duration);
      state.ring_progress=p;
      state.ring_alpha=(1.-p)*(1.-p);
    }
    return state;
  }
  if(press_pulse_animation(kind)){
    if(key.pressed_at<0||now<key.pressed_at)return state;
    const double p=progress(key.pressed_at,duration);
    if(p<=0||p>=1)return state;
    constexpr double pi=3.141592653589793;
    const double envelope=std::sin(pi*p)*(1-p);
    if(kind=="pop")state.scale=1+.24*envelope;
    else if(kind=="punch"){
      state.stretch_x=1+.22*envelope;state.stretch_y=1-.38*envelope;
    }else if(kind=="bounce")state.offset_y=-.17*std::sin(2*pi*p)*(1-p);
    else if(kind=="wobble")state.rotation=.20*std::sin(4*pi*p)*(1-p);
    else if(kind=="flash")state.flash_alpha=.42*std::sin(pi*std::min(1.,p*1.15))*(1-p);
    else if(kind=="edge_pulse"){state.ring_progress=p;state.ring_alpha=.95*std::sin(pi*p)*(1-p);}
    else if(kind=="lane_strobe")state.lane_alpha=.42*envelope;
    return state;
  }
  if(kind!="compress" && kind!="spring")return state;
  auto pressed_scale=[&](Time at){
    if(key.pressed_at<0)return .84;
    double p=std::clamp(double(at-key.pressed_at)/(duration*.5),0.,1.);
    return 1.-.16*(1.-std::pow(1.-p,3));
  };
  if(key.down || (key.released_at>=0 && now<key.released_at)){
    state.scale=pressed_scale(now);
  }else if(key.released_at>=0){
    double p=progress(key.released_at,duration);
    double start=pressed_scale(key.released_at);
    if(kind=="spring")
      state.scale=1.-(1.-start)*std::exp(-5.*p)*std::cos(10.*p)*(1.-p);
    else
      state.scale=1.-(1.-start)*std::pow(1.-p,3);
  }
  return state;
}
}
