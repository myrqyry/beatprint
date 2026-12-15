#pragma once
#include "overlay_model.hpp"
namespace jkps {
struct CompanionPointer {
  bool ready=false,present=false,touch=false;
  double x=0,y=0,pressure=0;
  Time activity=-1;
  bool operator==(const CompanionPointer&)const=default;
};
// A sampled desktop cursor is not a pen: it rests after inactivity,
// and its button state is binary rather than measured pressure.
inline CompanionPointer mouse_sample(const CompanionPointer& old,bool valid,int x,int y,int w,int h,bool down,Time now){
  if(!valid||w<2||h<2)return {};
  CompanionPointer p{true,false,down,std::clamp(double(x)/(w-1),0.,1.),
    std::clamp(double(y)/(h-1),0.,1.),down?1.:0.,old.activity};
  if(!old.ready||old.x!=p.x||old.y!=p.y||old.touch!=p.touch)p.activity=now;
  p.present=down||now-p.activity<1500;
  return p;
}
}
