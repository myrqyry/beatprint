#pragma once
#include "clock_bounds.hpp"
#include "tosu.hpp"
#include "rhythm.hpp"
#include <array>
#include <cmath>
#include <optional>

namespace jkps {
enum class ChartClockState { Off, Waiting, NoAgeBound, Acquiring, RateOnly, Tempo, Grid };
struct ChartGridTick {
  ClockRange host{};
  bool major=false;
  bool operator==(const ChartGridTick&)const=default;
};
struct ChartClockView {
  ChartClockState state=ChartClockState::Off;
  int assumed_age_ms=0,subdivision=0;
  std::optional<ClockRange> rate,beat_ms,grid_offset_ms;
  std::optional<double> reported_bpm;
  AnalyticsPolicy policy;
  RhythmAnalytics rhythm;
  int64_t begin=-1,end=-1;
  std::array<ChartGridTick,96> ticks{};
  size_t tick_count=0;
  bool operator==(const ChartClockView&)const=default;
};
inline const char* chart_clock_label(ChartClockState s){
  switch(s){
    case ChartClockState::Off:return "Off";
    case ChartClockState::Waiting:return "Waiting / paused / stale";
    case ChartClockState::NoAgeBound:return "No sample age bound";
    case ChartClockState::Acquiring:return "Acquiring rate";
    case ChartClockState::RateOnly:return "Rate only";
    case ChartClockState::Tempo:return "Tempo estimate";
    case ChartClockState::Grid:return "Grid estimate";
  }
  return "Unavailable";
}
// A separate read-only analytics view; never uses hitErrorArray to infer a
// note identity or treats a receive timestamp as a sample timestamp.
class ClockBridge {
  ClockBounds bounds;
  uint64_t epoch=0;
  int64_t observed=-1,segment_begin=-1,capture_floor=-1;
  std::optional<MapTiming> segment;
  std::optional<double> observed_map;
  double segment_end=0;
  int configured_age=-1;
public:
  void reset(){bounds.reset();observed=segment_begin=-1;segment.reset();observed_map.reset();segment_end=0;}
  void capture_gap(int64_t at){reset();capture_floor=at;}
  ChartClockView view(const TelemetryReceipt& r,int64_t now,bool enabled,int age,
                      int subdivision,const RhythmHistory& history,size_t lanes,
                      AnalyticsPolicy fallback){
    ChartClockView out;
    if(!enabled){reset();return out;}
    out.assumed_age_ms=std::clamp(age,0,1000);
    out.subdivision=std::clamp(subdivision,1,8);
    out.state=ChartClockState::Waiting;
    if(configured_age!=out.assumed_age_ms){reset();configured_age=out.assumed_age_ms;}
    const auto& s=r.snapshot;
    if(!s||!s->playing||s->context.activity==Activity::watching||
       s->in_break.value_or(false)||(s->native&&(s->native->paused||s->native->replay))||
       !s->map_time_ms||r.map_received_ms<0||r.map_received_ms<=capture_floor||now<r.map_received_ms||
       now-r.map_received_ms>500){reset();return out;}
    out.reported_bpm=s->bpm;
    if(!out.assumed_age_ms){reset();out.state=ChartClockState::NoAgeBound;return out;}
    if(epoch!=r.clock_epoch){reset();epoch=r.clock_epoch;}
    const double map=*s->map_time_ms,evaluated=double(now)+1.;
    if(!std::isfinite(map)){reset();return out;}
    if(observed==r.map_received_ms&&observed_map&&*observed_map!=map){reset();out.state=ChartClockState::Acquiring;return out;}
    if(observed!=r.map_received_ms){
      observed=r.map_received_ms;observed_map=map;
      // An explicit user assumption is NOT a provider-verified bound.
      // Include one millisecond for host receipt quantization.
      if(!bounds.observe(epoch,true,double(observed)+1.,
                          ClockObservation{map,double(observed)-out.assumed_age_ms-1.,double(observed)+1.})){
        reset();return out;
      }
    }
    // Timing data is provider map-coordinate geometry. Do not use common
    // BPM as phase or multiply already mod-adjusted currentBpm again.
    std::optional<MapTiming> point;
    double next=1e8;
    for(auto t:s->timing){
      if(!std::isfinite(t.time)||!std::isfinite(t.beat_ms)||t.beat_ms<30||t.beat_ms>60000)continue;
      if(t.time>map){next=t.time;break;}
      point=t;
    }
    if(point!=segment||next!=segment_end){
      segment=point;segment_end=next;segment_begin=std::max(observed,r.received_ms)+1;
    }
    auto rate=bounds.rate(evaluated);
    if(!rate||rate->hi-rate->lo>.06){out.state=ChartClockState::Acquiring;return out;}
    out.state=ChartClockState::RateOnly;out.rate=rate;
    if(!segment||map<segment->time||segment_begin<0)return out;
    const auto cover=bounds.covered(evaluated);
    if(!cover)return out;
    const auto beat=ClockRange{segment->beat_ms/rate->hi,segment->beat_ms/rate->lo};
    if(!std::isfinite(beat.lo)||beat.lo<=0||beat.hi/beat.lo>1.1)return out;
    out.beat_ms=beat;out.state=ChartClockState::Tempo;
    // A chart segment must have been observed before classifying local
    // events, and its upper endpoint must not cross into a future segment.
    // Cutoff is exclusive, end inclusive (RhythmHistory contract).
    const auto begin=std::max<int64_t>(segment_begin,int64_t(std::ceil(cover->lo)));
    const auto end=int64_t(std::floor(cover->hi));
    if(end<=begin)return out;
    auto mb=bounds.map_at(double(begin),evaluated),me=bounds.map_at(double(end),evaluated);
    if(!mb||!me||mb->lo<segment->time||me->hi>=segment_end)return out;
    const double period=(beat.lo+beat.hi)/2,scale=period/500.;
    const double step=period/out.subdivision;
    if(step<4.)return out; // below the host clock’s practical resolution
    auto policy=fallback.normalized();
    policy.chord_ms=int(std::lround(std::min(policy.chord_ms*scale,step*.25)));
    policy.stream_gap_ms=int(std::lround(std::min(policy.stream_gap_ms*scale,step*1.15)));
    policy.burst_ms=int(std::lround(policy.burst_ms*scale));
    policy.cadence_ms=int(std::lround(policy.cadence_ms*scale));
    out.policy=policy.normalized(true);
    out.begin=std::max(begin,end-out.policy.window_ms);out.end=end;
    out.rhythm=history.analytics(end,lanes,out.policy,out.begin,true);
    // Compare one measured physical tap against a user-selected chart
    // subdivision, not a provider judgment. If the nearest grid tick is
    // ambiguous, do not give a signed error.
    const double map_step=segment->beat_ms/out.subdivision;
    for(auto it=history.hits.rbegin();it!=history.hits.rend();++it){
      if(it->time>end)continue;
      if(it->time<=out.begin)break;
      auto at=bounds.map_at(double(it->time),evaluated);
      if(!at||at->lo<segment->time||at->hi>=segment_end)break;
      const auto k=std::floor((at->lo-segment->time)/map_step+.5);
      if(k!=std::floor((at->hi-segment->time)/map_step+.5))break;
      const double tick=segment->time+k*map_step;
      if(tick<segment->time||tick>=segment_end)break;
      auto host=bounds.host_at(tick,evaluated);
      if(host&&host->hi-host->lo<=std::min(20.,step*.5)){
        out.grid_offset_ms=ClockRange{double(it->time)-host->hi,double(it->time)-host->lo};
      }
      break;
    }
    // Bounded latest grid ticks, only where the *entire* host interval
    // lies within the covered segment. Very dense maps may omit old ticks.
    const auto last=static_cast<int64_t>(std::floor((me->hi-segment->time)/map_step));
    for(int64_t k=last;k>=0&&last-k<384&&out.tick_count<out.ticks.size();--k){
      const auto tick=segment->time+double(k)*map_step;
      if(tick>=segment_end)continue;
      if(tick<mb->lo)break;
      auto host=bounds.host_at(tick,evaluated);
      if(host&&host->lo>=double(out.begin)&&host->hi<=double(end)&&host->hi-host->lo<=std::min(20.,step*.5))
        out.ticks[out.tick_count++]={*host,k%out.subdivision==0};
    }
    if(out.tick_count||out.grid_offset_ms)out.state=ChartClockState::Grid;
    return out;
  }
};
}
