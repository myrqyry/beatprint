#pragma once
#include <algorithm>
#include <array>
#include <span>
#include <cmath>
#include <cstdint>
#include <limits>
#include <bit>
#include <deque>
#include <vector>
#include <string_view>
namespace jkps {
struct RhythmHit { size_t lane; int64_t time; };
struct RhythmMetrics { size_t intervals=0; double median=0,jitter=0; };
struct TimingMoments {
  unsigned count=0;
  double mean=0,m2=0;
  void add(double value){
    ++count;const auto delta=value-mean;mean+=delta/count;m2+=delta*(value-mean);
  }
  double sd()const{return count?std::sqrt(std::max(0.,m2/count)):0.;}
  bool operator==(const TimingMoments&)const=default;
};
struct AnalyticsPolicy {
  int window_ms=12000,chord_ms=20,burst_ms=250,cadence_ms=1000,stream_gap_ms=250,stream_min=3;
  AnalyticsPolicy normalized(bool chart=false)const{
    return {std::clamp(window_ms,2000,12000),std::clamp(chord_ms,1,80),
      std::clamp(burst_ms,chart?1:50,1000),std::clamp(cadence_ms,chart?1:100,2000),
      std::clamp(stream_gap_ms,chart?1:50,1000),std::clamp(stream_min,3,16)};
  }
  bool operator==(const AnalyticsPolicy&)const=default;
};
inline AnalyticsPolicy analytics_preset(std::string_view preset,AnalyticsPolicy custom={}){
  if(preset=="rapid")return {8000,12,150,750,180,3};
  if(preset=="chord")return {12000,35,250,1000,300,3};
  if(preset=="hold")return {12000,20,500,1500,400,3};
  return preset=="custom"?custom.normalized():AnalyticsPolicy{};
}
struct RhythmAnalytics {
  std::array<unsigned,32> lanes{};
  std::array<TimingMoments,32> cadence{};
  TimingMoments group_gaps;
  std::array<unsigned,9> gap_bins{};
  uint32_t recent_chord=0;
  int64_t recent_chord_at=-1;
  unsigned longest_stream=0,current_stream=0;
  double stream_rate=0;
  unsigned presses=0,groups=0,chords=0,widest=0,repeats=0,peak250=0,recent250=0;
  bool truncated=false;
  bool operator==(const RhythmAnalytics&)const=default;
};
struct ResponsiveRate {
  unsigned rolling=0;
  double sensitive=0;
  std::array<unsigned,32> lanes{};
  std::array<double,32> sensitive_lanes{};
  bool truncated=false;
};
struct RhythmHistory {
  std::deque<RhythmHit> hits;
  std::deque<int64_t> intervals;
  int64_t anchor=-1,group=-1,last=-1,last_evicted=-1;
  void prune(int64_t now){
    while(!hits.empty() && hits.front().time<=now-12000)hits.pop_front();
    if(last>=0 && now-last>2000){group=-1;intervals.clear();}
  }
  void hit(size_t lane,int64_t t){
    prune(t);
    if(anchor<0)anchor=t;
    if(group<0)group=t;
    else if(t-group>20){
      auto interval=t-group;
      if(interval>2000)intervals.clear();
      else{
        intervals.push_back(interval);
        if(intervals.size()>16)intervals.pop_front();
      }
      group=t;
    }
    last=t;hits.push_back({lane,t});
    if(hits.size()>2048){last_evicted=hits.front().time;hits.pop_front();}
  }
  // Existing chronological history, no second event stream. Groups
  // have a configurable fixed anchor and at most one press per lane.
  RhythmAnalytics analytics(int64_t now,size_t lane_count,AnalyticsPolicy policy={},int64_t since=std::numeric_limits<int64_t>::min(),bool chart=false)const{
    policy=policy.normalized(chart);
    RhythmAnalytics out;
    const auto cutoff=std::max(since,now-policy.window_ms);
    out.truncated=last_evicted>=0&&last_evicted>cutoff&&last_evicted<=now;
    lane_count=std::min(lane_count,out.lanes.size());
    auto left=hits.begin();
    while(left!=hits.end()&&left->time<=cutoff)++left;
    auto start=left;
    unsigned burst=0;uint32_t chord=0;
    int64_t anchor_time=0;size_t prior=out.lanes.size();
    std::array<int64_t,32> previous_lane;previous_lane.fill(-1);
    int64_t stream_first=-1,stream_last=-1;
    unsigned run=0;
    auto close_group=[&]{
      if(!chord)return;
      const auto width=unsigned(std::popcount(chord));
      ++out.groups;if(width>1)++out.chords;out.widest=std::max(out.widest,width);
      out.recent_chord=width>1&&now-anchor_time<=policy.burst_ms?chord:0;
      out.recent_chord_at=out.recent_chord?anchor_time:-1;
      const auto gap=anchor_time-stream_last;
      if(stream_last>=0&&gap>0&&gap<=policy.stream_gap_ms){
        out.group_gaps.add(double(gap));++out.gap_bins[std::min<int64_t>(8,gap/50)];
      }
      if(stream_last<0||gap<=0||gap>policy.stream_gap_ms){run=1;stream_first=anchor_time;}
      else ++run;
      stream_last=anchor_time;
      if(run>=unsigned(policy.stream_min))out.longest_stream=std::max(out.longest_stream,run);
    };
    for(auto it=start;it!=hits.end()&&it->time<=now;++it){
      if(it->lane>=lane_count)continue;
      ++out.presses;++out.lanes[it->lane];
      auto& previous=previous_lane[it->lane];
      if(previous>=0&&it->time-previous<=policy.cadence_ms)out.cadence[it->lane].add(double(it->time-previous));
      previous=it->time;
      if(prior==it->lane)++out.repeats;
      prior=it->lane;
      const uint32_t bit=uint32_t(1)<<it->lane;
      if(!chord||it->time-anchor_time>policy.chord_ms||(chord&bit)){
        close_group();chord=0;anchor_time=it->time;
      }
      chord|=bit;
      ++burst;
      while(left!=it&&left->time<=it->time-policy.burst_ms){
        if(left->lane<lane_count)--burst;
        ++left;
      }
      out.peak250=std::max(out.peak250,burst);
      if(it->time>now-policy.burst_ms)++out.recent250;
    }
    close_group();
    if(run>=unsigned(policy.stream_min)&&now-stream_last<=policy.stream_gap_ms&&stream_last>stream_first){
      out.current_stream=run;out.stream_rate=1000.*(run-1)/(stream_last-stream_first);
    }
    return out;
  }
  // Inspired by osu!kps (UnnamedOrange, MIT). Evaluate every
  // candidate suffix, without its early-exit heuristic or unbounded history.
  ResponsiveRate responsive_rate(int64_t now,size_t lane_count)const{
    ResponsiveRate out;
    lane_count=std::min(lane_count,out.lanes.size());
    out.truncated=last_evicted>=0&&last_evicted>now-2500&&last_evicted<=now;
    unsigned count=0;std::array<unsigned,32> counts{};
    for(auto it=hits.rbegin();it!=hits.rend();++it){
      if(it->time>now)continue;
      const auto age=now-it->time;
      if(age>=2500)break;
      if(it->lane>=lane_count)continue;
      const auto denominator=std::max(2./3.,age/1000.);
      out.sensitive=std::max(out.sensitive,++count/denominator);
      auto& lane=out.sensitive_lanes[it->lane];
      lane=std::max(lane,++counts[it->lane]/denominator);
      if(age<1000){++out.rolling;++out.lanes[it->lane];}
    }
    return out;
  }
  static double median_in_place(std::span<double> values){
    if(values.empty())return 0;
    std::sort(values.begin(),values.end());
    size_t n=values.size();
    return n%2?values[n/2]:(values[n/2-1]+values[n/2])/2;
  }
  static double median(std::vector<double> values){return median_in_place(values);}
  RhythmMetrics metrics(int64_t now)const{
    if(last<0 || now-last>2000 || intervals.empty())return {};
    // Normal history retains at most 16 intervals. Public history data
    // can also be constructed directly by callers, so retain a safe
    // fallback for unusually large externally supplied histories.
    std::array<double,16> scratch;
    std::vector<double> overflow;
    std::span<double> values;
    if(intervals.size()<=scratch.size())values=std::span(scratch).first(intervals.size());
    else{overflow.resize(intervals.size());values=overflow;}
    std::copy(intervals.begin(),intervals.end(),values.begin());
    const double mid=median_in_place(values);
    for(auto& v:values)v=std::abs(v-mid);
    return {values.size(),mid,median_in_place(values)};
  }
  double grid_offset(int64_t t,int bpm,int subdivision)const{
    if(anchor<0 || bpm<=0 || subdivision<=0)return 0;
    double step=60000./bpm/subdivision;
    return std::remainder(double(t-anchor),step);
  }
  void reset(){hits.clear();intervals.clear();anchor=group=last=last_evicted=-1;}
};
}
