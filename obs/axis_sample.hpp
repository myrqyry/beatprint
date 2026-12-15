#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
namespace jkps {
// Current calibrated joydev position, not an encoder delta or angle.
struct AxisSample {
  int axis=-1,direction=0;
  int16_t raw=0;
  bool valid()const{return axis>=0&&(direction==-1||direction==1);}
  bool operator==(const AxisSample&)const=default;
};
using AxisSamples=std::array<AxisSample,32>;
inline double normalize_pad_axis(int raw){return std::clamp(raw/32767.,-1.,1.);}
inline double axis_magnitude(AxisSample sample){
  return sample.valid()?std::max(0.,normalize_pad_axis(sample.raw)*sample.direction):0.;
}
}
