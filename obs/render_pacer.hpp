#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "render_deadline.hpp"
namespace jkps {
// All time arguments are monotonic host milliseconds. Only animation
// requests are throttled; new input/state changes bypass the cadence.
class RenderPacer {
  uint64_t sequence=0,latest=0,accepted=0;
  int64_t last_submit=-1,progress_since=-1,cooldown_until=0;
  double raster_ms=0;
  bool deadline_enabled=false;
  RenderDeadline deadline;
public:
  void enable_deadline(bool enabled){deadline_enabled=enabled;deadline.reset();}
  void observe_render(int64_t now){if(deadline_enabled)deadline.render(now);}
  bool deadline_ready(int64_t now)const{return deadline_enabled&&deadline.target(now).has_value();}
  bool deadline_defers(int64_t now)const{return deadline_enabled&&!deadline.permits(now,waiting());}
  static constexpr int64_t max_age_ms=80,cooldown_ms=1000;
  int interval_ms()const{
    return std::clamp(int(std::ceil(raster_ms*2)),16,50);
  }
  bool async_allowed(int64_t now)const{return now>=cooldown_until;}
  bool waiting()const{return latest!=accepted;}
  bool can_submit(int64_t now,bool urgent)const{
    return urgent||((last_submit<0||now-last_submit>=interval_ms())&&
      (!deadline_enabled||deadline.permits(now,waiting())));
  }
  uint64_t submitted(int64_t now){
    if(!waiting())progress_since=now;
    last_submit=now;latest=++sequence;if(deadline_enabled)deadline.submitted(now);return latest;
  }
  bool overdue(int64_t now)const{
    return waiting()&&now-progress_since>=max_age_ms;
  }
  bool accept(uint64_t serial,int64_t submitted_at,int64_t now,double paint_us,int64_t ready_at=-1){
    if(serial<=accepted||serial>latest||submitted_at>now||now-submitted_at>=max_age_ms)return false;
    accepted=serial;progress_since=waiting()?now:-1;
    if(deadline_enabled&&ready_at>=submitted_at&&ready_at<=now)deadline.completed(submitted_at,ready_at);
    if(std::isfinite(paint_us)&&paint_us>=0){
      const double sample=std::min(paint_us/1000.,100.);
      raster_ms=raster_ms==0?sample:.8*raster_ms+.2*sample;
    }
    return true;
  }
  void invalidate(){
    latest=accepted=sequence;last_submit=progress_since=-1;cooldown_until=0;raster_ms=0;deadline.reset();
  }
  void fallback(int64_t now){invalidate();cooldown_until=now+cooldown_ms;}
};
}
