#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
namespace jkps {
// Optional async-only scheduling policy. Local steady-clock timestamps
// are directly comparable; no phase is invented from a nominal OBS FPS.
// It never sleeps, waits on a worker, or changes urgent dispatch.
class RenderDeadline {
  std::array<double,8> cadence{};
  std::array<double,16> service{};
  size_t cadence_count=0,service_count=0;
  int64_t last_render=-1,last_target=-1;
  double period=0,lead=0;
  template<size_t N>
  static double quantile(std::array<double,N> xs,size_t count,double p){
    const auto n=std::min(count,N);
    if(!n)return 0;
    // Small fixed-array insertion sort avoids an oversized introsort
    // instantiation and keeps all index bounds explicit.
    for(size_t i=1;i<n;++i){
      const double v=xs[i];size_t j=i;
      while(j&&xs[j-1]>v){xs[j]=xs[j-1];--j;}
      xs[j]=v;
    }
    return xs[std::max<size_t>(1,size_t(std::ceil(p*n)))-1];
  }
public:
  void reset(){cadence_count=service_count=0;period=lead=0;last_render=last_target=-1;}
  void render(int64_t now){
    if(last_render>=0){
      const auto dt=now-last_render;
      if(dt>=0&&dt<=2)return; // multiple draws in one local frame
      if(dt<5||dt>50){reset();last_render=now;return;}
      cadence[cadence_count++%cadence.size()]=double(dt);
      const auto med=quantile(cadence,cadence_count,.5);
      const auto spread=quantile(cadence,cadence_count,1.)-quantile(cadence,cadence_count,.1);
      period=cadence_count>=5&&spread<=std::max(3.,med*.25)?med:0;
    }
    last_render=now;
  }
  void completed(int64_t submitted,int64_t ready){
    if(ready<submitted||ready-submitted>=80)return;
    service[service_count++%service.size()]=double(ready-submitted);
    lead=service_count>=4?quantile(service,service_count,.9)+2.:0;
  }
  std::optional<int64_t> target(int64_t now)const{
    if(period<=0||lead<=0||last_render<0||now<last_render||now-last_render>std::min(50.,period*2.))return {};
    const auto slots=std::max(1.,std::ceil((double(now-last_render)+lead)/period));
    return last_render+int64_t(std::ceil(slots*period));
  }
  bool permits(int64_t now,bool waiting)const{
    auto t=target(now);
    if(!t)return true; // acquire/holdover: existing pacing remains authoritative
    if(waiting)return false; // don't replace in-flight animation-only work
    return last_target<0||double(*t-last_target)>period*.5;
  }
  void submitted(int64_t now){last_target=target(now).value_or(-1);}
};
}
