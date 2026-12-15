#pragma once
#include "overlay_model.hpp"
#include <cmath>
#include <array>
#include <optional>
#include <string_view>
namespace jkps {
inline bool valid_trail_fx(std::string_view kind){
  return kind=="solid"||kind=="off"||kind=="ghost"||kind=="smear"||kind=="ribbon"||
    kind=="segmented"||kind=="sparks"||kind=="particles"||kind=="wave"||kind=="glow"||kind=="inertia"||kind=="echo"||kind=="fuzz"||kind=="tremolo"||kind=="note"||kind=="release_rings";
}
inline bool trail_redraw_needed(const Trail& t,Time painted,int duration,std::string_view kind){
  if(kind=="off"||duration<=0)return false;
  if(kind=="release_rings")return t.observed&&t.end>=0&&painted<t.end+duration;
  const auto edge=(kind=="particles"||kind=="sparks"||kind=="inertia"||kind=="echo"||t.end<0)?t.start:t.end;
  return painted<edge+duration;
}
struct TrailSpan {double near,far;};
inline std::optional<TrailSpan> trail_span(const Trail& t,Time now,int duration,int height){
  if(duration<=0||height<=0||t.start>now)return {};
  const Time end=t.end<0?now:std::min(t.end,now);
  const double factor=double(height)/duration;
  const double near=std::max(0.,double(now-end)*factor);
  if(near>=height)return {};
  const double far=std::min(double(height),std::max(double(now-t.start)*factor,near+2));
  if(far<=near)return {};
  return TrailSpan{near,far};
}
struct NoteTrail {TrailSpan span;bool head,tail;};
inline std::optional<NoteTrail> note_trail(const Trail& t,Time now,int duration,int height){
  auto span=trail_span(t,now,duration,height);
  if(!span)return {};
  return NoteTrail{*span,now-t.start<duration,t.observed&&t.end>=0&&t.end<=now};
}
inline uint32_t fx_hash(uint32_t x){
  x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return x;
}
// Pure visual transforms: no synthetic input, no feedback into Model.
// All positions/opacity depend on event timestamps, not render cadence.
struct TrailPulse { double distance,alpha; };
inline std::optional<TrailPulse> release_ring(const Trail& t,Time now,int duration){
  if(!t.observed||t.end<0||now<t.end||duration<=0||now-t.end>=duration)return {};
  const double p=double(now-t.end)/duration;
  return TrailPulse{p,(1-p)*(1-p)};
}
inline std::optional<TrailPulse> inertia_pulse(Time start,Time now,int duration){
  if(duration<=0||now<start||now-start>=duration)return {};
  const double p=double(now-start)/duration;
  return TrailPulse{-std::expm1(-3*p)/-std::expm1(-3.),(1-p)*(1-p)};
}
struct EchoPulses {std::array<TrailPulse,8> items{};int count=0;};
inline EchoPulses echo_pulses(Time start,Time now,int duration,int density){
  EchoPulses out;
  if(duration<=0||now<start||now-start>=duration)return out;
  density=std::clamp(density,1,8);
  const double p=double(now-start)/duration,spacing=.5/density;
  double feedback=1;
  for(int i=0;i<density;++i){
    const double age=p-i*spacing;
    if(age<0)break;
    out.items[out.count++]={age,(1-p)*feedback};
    feedback*=.55;
  }
  return out;
}
inline double fuzz_offset(Time start,size_t lane,double progress,int density){
  const double x=std::clamp(progress,0.,1.)*std::clamp(density,1,8)*3;
  const auto cell=uint32_t(x);
  const auto seed=fx_hash(uint32_t(start)^fx_hash(uint32_t(lane+1)));
  auto sample=[&](uint32_t i){return 2.*double(fx_hash(seed^fx_hash(i))&65535)/65535.-1.;};
  const double u=x-cell,t=u*u*(3-2*u);
  return std::lerp(sample(cell),sample(cell+1),t);
}
inline double tremolo_alpha(double progress,int density){
  return .1+.9*(.5+.5*std::cos(6.283185307179586*std::clamp(density,1,8)*progress));
}
struct TrailParticle {
  double x,distance,alpha,size;
  bool operator==(const TrailParticle&)const=default;
};
inline TrailParticle trail_particle(Time start,size_t lane,int index,double progress){
  const auto seed=fx_hash(uint32_t(start)^fx_hash(uint32_t(lane+1))^fx_hash(uint32_t(index+1)));
  auto unit=[](uint32_t v){return double(v&65535)/65535.;};
  const double p=std::clamp(progress,0.,1.);
  double u=unit(seed),v=unit(fx_hash(seed)),w=unit(fx_hash(seed+1));
  return {.5+(u-.5)*(.25+.68*p),std::clamp(p*(.55+.44*v),0.,1.),
    (1-p)*(1-p)*(.6+.4*w),.6+.4*v};
}
}
