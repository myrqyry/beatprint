#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include <cstdint>
#include <limits>

namespace jkps {
struct MapTiming {
  double time=0,beat_ms=0;
  bool operator==(const MapTiming&)const=default;
};
struct MapStrain {
  double time=0,value=0;
  bool operator==(const MapStrain&)const=default;
};
struct MapTick {
  double time=0;
  bool major=false;
};
constexpr size_t max_map_points=1024;
inline void normalize_timing(std::vector<MapTiming>& points){
  // Equal offsets use the last timing point from the source.
  std::stable_sort(points.begin(),points.end(),[](auto a,auto b){return a.time<b.time;});
  size_t n=0;
  for(const auto p:points){
    if(n && points[n-1].time==p.time)points[n-1]=p;
    else points[n++]=p;
  }
  points.resize(n);
}
inline void normalize_strain(std::vector<MapStrain>& points){
  std::sort(points.begin(),points.end(),[](auto a,auto b){return a.time<b.time;});
  size_t n=0;
  for(const auto p:points){
    if(n && points[n-1].time==p.time)points[n-1].value=std::max(points[n-1].value,p.value);
    else points[n++]=p;
  }
  points.resize(n);
  if(n<=max_map_points)return;
  // Preserve endpoints and peaks instead of truncating the end of long maps.
  std::vector<MapStrain> reduced;reduced.reserve(max_map_points);
  reduced.push_back(points.front());
  for(size_t i=0;i<max_map_points-2;++i){
    const size_t lo=1+i*(n-2)/(max_map_points-2);
    const size_t hi=1+(i+1)*(n-2)/(max_map_points-2);
    reduced.push_back(*std::max_element(points.begin()+lo,points.begin()+hi,
      [](auto a,auto b){return a.value<b.value;}));
  }
  reduced.push_back(points.back());points=std::move(reduced);
}
inline std::vector<MapTick> map_ticks(const std::vector<MapTiming>& points,double begin,double end,int subdivision){
  std::vector<MapTick> ticks;
  if(!std::isfinite(begin)||!std::isfinite(end)||begin>end||end-begin>60000||
      std::abs(begin)>100000000||std::abs(end)>100000000)return ticks;
  subdivision=std::clamp(subdivision,1,8);
  for(size_t i=0;i<points.size();++i){
    const auto p=points[i];
    if(!std::isfinite(p.time)||std::abs(p.time)>100000000||!std::isfinite(p.beat_ms)||p.beat_ms<30||p.beat_ms>60000)continue;
    const double next=i+1<points.size()?points[i+1].time:std::numeric_limits<double>::infinity();
    if(p.time>end||next<=begin)continue;
    double step=p.beat_ms/subdivision;
    auto k=static_cast<int64_t>(std::ceil((std::max(begin,p.time)-p.time)/step-1e-9));
    for(;;++k){
      const auto t=p.time+k*step;
      if(t>end+1e-7||t>=next-1e-7||ticks.size()>=4096)break;
      ticks.push_back({t,k%subdivision==0});
    }
    if(ticks.size()>=4096)break;
  }
  return ticks;
}
}
