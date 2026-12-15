#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace jkps {
// All time arguments are monotonic host milliseconds. Only animation
// requests are throttled; new input/state changes bypass the cadence.
class RenderPacer {
  uint64_t sequence=0,latest=0,accepted=0;
  int64_t last_submit=-1,progress_since=-1,cooldown_until=0;
  double raster_ms=0;
public:
  static constexpr int64_t max_age_ms=80,cooldown_ms=1000;
  int interval_ms()const{
    return std::clamp(int(std::ceil(raster_ms*2)),16,50);
  }
  bool async_allowed(int64_t now)const{return now>=cooldown_until;}
  bool waiting()const{return latest!=accepted;}
  bool can_submit(int64_t now,bool urgent)const{
    return urgent||last_submit<0||now-last_submit>=interval_ms();
  }
  uint64_t submitted(int64_t now){
    if(!waiting())progress_since=now;
    last_submit=now;latest=++sequence;return latest;
  }
  bool overdue(int64_t now)const{
    return waiting()&&now-progress_since>=max_age_ms;
  }
  bool accept(uint64_t serial,int64_t submitted_at,int64_t now,double paint_us){
    if(serial<=accepted||serial>latest||submitted_at>now||now-submitted_at>=max_age_ms)return false;
    accepted=serial;progress_since=waiting()?now:-1;
    if(std::isfinite(paint_us)&&paint_us>=0){
      const double sample=std::min(paint_us/1000.,100.);
      raster_ms=raster_ms==0?sample:.8*raster_ms+.2*sample;
    }
    return true;
  }
  void invalidate(){
    latest=accepted=sequence;last_submit=progress_since=-1;cooldown_until=0;raster_ms=0;
  }
  void fallback(int64_t now){invalidate();cooldown_until=now+cooldown_ms;}
};
}
