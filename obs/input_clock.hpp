#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>

namespace jkps {
// Map 32-bit source milliseconds to the monotonic host clock. The reference
// at "observed" unwraps around the nearest epoch even after a long idle.
inline int64_t input_clock_ms(){
  return std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count();
}
class InputClock {
  uint32_t source_anchor=0;
  int64_t host_anchor=0;
  bool calibrated=false;
public:
  void reset(){calibrated=false;}
  bool ready()const{return calibrated;}
  void calibrate(uint32_t source,int64_t host){
    source_anchor=source;host_anchor=host;calibrated=true;
  }
  int64_t map(uint32_t source,int64_t observed)const{
    if(!calibrated)return observed;
    const uint32_t estimate=source_anchor+static_cast<uint32_t>(observed-host_anchor);
    const uint32_t difference=source-estimate;
    const int64_t delta=difference<=0x7fffffffu?int64_t(difference):int64_t(difference)-0x100000000LL;
    // A coarse clock or a poll overlapping a new edge may report slightly
    // ahead of our observation. Never publish events in the future.
    return std::min(observed,observed+delta);
  }
};
}
