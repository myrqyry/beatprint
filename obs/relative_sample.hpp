#pragma once
#include <array>
#include <cstdint>
#include <algorithm>
namespace jkps {
struct RelativeSample {
  bool valid=false,rate_valid=false;
  uint64_t epoch=0,session=0;
  int64_t net=0,travel=0,delta=0,at=-1;
  double rate=0;
  bool operator==(const RelativeSample&)const=default;
};
using RelativeSamples=std::array<RelativeSample,2>;
inline bool relative_recent(const RelativeSample& s,int64_t now){
  return s.valid&&s.at>=0&&now>=s.at&&now-s.at<180;
}
enum class RelativeDisplayState {unavailable,ready,idle,negative,positive,balanced};
struct RelativeDisplay {
  RelativeDisplayState state=RelativeDisplayState::unavailable;
  int64_t net=0,travel=0;
  bool rate_valid=false;
  double rate=0;
  bool operator==(const RelativeDisplay&)const=default;
};
inline RelativeDisplay relative_display(const RelativeSample& s,int64_t now){
  if(!s.valid)return {};
  RelativeDisplay v;
  v.net=s.net;v.travel=s.travel;
  v.state=s.at<0?RelativeDisplayState::ready:RelativeDisplayState::idle;
  if(relative_recent(s,now)){
    v.state=s.delta<0?RelativeDisplayState::negative:s.delta>0?RelativeDisplayState::positive:RelativeDisplayState::balanced;
    v.rate_valid=s.rate_valid;v.rate=s.rate_valid?s.rate:0;
  }
  return v;
}
inline bool relative_display_changed(const RelativeSamples& before,const RelativeSamples& after,int64_t old_now,int64_t now){
  for(size_t i=0;i<before.size();++i)
    if(relative_display(before[i],old_now)!=relative_display(after[i],now))return true;
  return false;
}
}
