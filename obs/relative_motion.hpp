#pragma once
#include "relative_sample.hpp"
#include <linux/input.h>
#include <vector>
namespace jkps {
inline bool relative_code(int code){
  return code==REL_DIAL||code==REL_WHEEL||code==REL_HWHEEL||
    code==REL_WHEEL_HI_RES||code==REL_HWHEEL_HI_RES||code==REL_X||code==REL_Y;
}
class RelativeMotion {
  struct Channel {
    bool requested=false;
    RelativeSample sample;
    int64_t pending=0,travel=0;
  };
  std::array<Channel,REL_MAX+1> channels{};
  uint64_t epoch=0;
  bool lost=false;
  static constexpr int64_t limit=int64_t(1)<<50;
  static int64_t bounded(int64_t a,int64_t b){return std::clamp(a+b,-limit,limit);}
public:
  void configure(const std::vector<int>& codes){
    for(size_t i=0;i<channels.size();++i){
      auto& c=channels[i];
      bool wanted=relative_code(int(i))&&std::find(codes.begin(),codes.end(),int(i))!=codes.end();
      if(wanted==c.requested)continue;
      c={};c.requested=wanted;
      if(wanted){c.sample.valid=!lost;c.sample.epoch=++epoch;}
    }
  }
  RelativeSample sample(int code)const{
    return relative_code(code)?channels[size_t(code)].sample:RelativeSample{};
  }
  void gap(){
    lost=true;
    for(auto& c:channels)if(c.requested){
      c.sample={};c.sample.epoch=++epoch;c.pending=c.travel=0;
    }
  }
  void resume(){
    lost=false;for(auto& c:channels)if(c.requested)c.sample.valid=true;
  }
  void observe(const input_event& e,int64_t now){
    if(lost)return;
    if(e.type==EV_REL&&relative_code(e.code)&&channels[e.code].requested){
      auto& c=channels[e.code];const int64_t v=e.value;
      c.pending=bounded(c.pending,v);c.travel=bounded(c.travel,v<0?-v:v);
    }else if(e.type==EV_SYN&&e.code==SYN_REPORT){
      for(auto& c:channels)if(c.requested&&c.travel){
        auto& s=c.sample;const auto dt=now-s.at;
        s.rate_valid=s.at>=0&&dt>0&&dt<=250;
        s.rate=s.rate_valid?1000.*c.pending/dt:0.;
        s.net=bounded(s.net,c.pending);s.travel=bounded(s.travel,c.travel);
        s.delta=c.pending;s.at=now;c.pending=c.travel=0;
      }
    }
  }
};
}
