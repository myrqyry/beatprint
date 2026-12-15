#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <deque>
#include <span>
#include <string>
#include <vector>
#include "rhythm.hpp"
namespace jkps {
using Time = int64_t;
struct Binding { std::string name, label; bool operator==(const Binding&)const=default; };
struct InputEvent { size_t lane; bool down; Time time; bool seed=false; };
inline std::string trim(std::string s) {
  auto first=s.find_first_not_of(" \t\r\n");
  return first==std::string::npos ? "" : s.substr(first,s.find_last_not_of(" \t\r\n")-first+1);
}
inline std::string lower(std::string s) {
  for(auto &c:s) c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}
inline bool is_pad_name(const std::string& name){return lower(name).rfind("pad",0)==0;}
inline std::vector<Binding> parse_bindings(const std::string& input) {
  std::vector<Binding> result;
  for(size_t p=0;p<input.size() && result.size()<32;) {
    auto end=input.find(',',p);
    auto item=trim(input.substr(p,end-p)); auto colon=item.find(':');
    auto name=trim(item.substr(0,colon));
    auto label=colon==std::string::npos ? name : trim(item.substr(colon+1));
    if(!name.empty() && std::none_of(result.begin(),result.end(),[&](auto& b){return lower(b.name)==lower(name);}))
      result.push_back({name,label.empty()?name:label});
    if(end==std::string::npos) break;
    p=end+1;
  }
  return result;
}
struct Trail { Time start; Time end=-1; bool observed=true; };
struct HoldSummary {
  TimingMoments completed;
  Time longest=0,current=0,occupied=0;
  bool observed_current=false,truncated=false;
};
struct InputAnalyticsSummary {
  AnalyticsPolicy policy;
  RhythmAnalytics rhythm;
  ResponsiveRate rate;
  std::array<HoldSummary,32> holds{};
};
struct Key {
  bool down=false;
  uint64_t count=0;
  Time pressed_at=-1,released_at=-1;
  std::deque<Trail> trails,holds;
  Time last_hold_evicted=-1;
};
// A retained hold can be a recovery seed rather than an observed
// rising edge. Do not infer a strike from the stale pressed_at field.
struct ObservedStrike {Time prior=-1;bool valid=false;};
inline ObservedStrike observed_strike(const Key& k){
  if(k.pressed_at<0||k.holds.empty())return {};
  const auto& latest=k.holds.back();
  if(!latest.observed||latest.start!=k.pressed_at)return {};
  const auto prior=k.holds.size()>1?&k.holds[k.holds.size()-2]:nullptr;
  return {prior&&prior->observed?prior->start:-1,true};
}
struct RateBucket { Time bin; uint64_t count; };
struct Model {
  explicit Model(size_t n=0):keys(n){}
  std::vector<Key> keys;
  std::deque<Time> presses;
  uint64_t total=0, peak=0;
  Time first=-1, now=0,last_press=-1,last_event=0;
  // Sparse 100 ms bins retain at most 30 seconds plus the rolling-rate window.
  std::deque<RateBucket> buckets,peak_buckets;
  RhythmHistory rhythm;
  void prune_buckets(Time t){
    while(!buckets.empty() && buckets.front().bin<t/100-310)buckets.pop_front();
  }
  static constexpr size_t peak_history_capacity=300;
  void prune_peaks(Time t){
    while(!peak_buckets.empty()&&peak_buckets.front().bin<t/1000-int64_t(peak_history_capacity-1))peak_buckets.pop_front();
  }
  void record_peak(Time t){
    prune_peaks(std::max(t,now));
    const auto bin=t/1000;
    auto update=[&](Time b,uint64_t value){
      if(!value||b<std::max(t,now)/1000-int64_t(peak_history_capacity-1))return;
      auto it=std::lower_bound(peak_buckets.begin(),peak_buckets.end(),b,[](const RateBucket& e,Time v){return e.bin<v;});
      if(it!=peak_buckets.end()&&it->bin==b)it->count=std::max(it->count,value);
      else peak_buckets.insert(it,{b,value});
    };
    update(bin,presses.size());
    // With no additional presses the count can only fall. Preserve
    // the next second's boundary value, even if no input arrives there.
    const auto carry=presses.end()-std::upper_bound(presses.begin(),presses.end(),bin*1000);
    update(bin+1,uint64_t(carry));
  }
  std::array<uint64_t,peak_history_capacity> peak_history()const{
    std::array<uint64_t,peak_history_capacity> result{};
    const auto first=now/1000-int64_t(result.size()-1);
    for(auto b:peak_buckets)if(b.bin>=first&&b.bin<=now/1000)result[size_t(b.bin-first)]=b.count;
    return result;
  }
  void record_rate(Time t){
    prune_buckets(t);
    if(!buckets.empty() && buckets.back().bin==t/100)++buckets.back().count;
    else buckets.push_back({t/100,1});
    last_press=t;
  }
  static constexpr size_t rate_history_capacity=301;
  std::span<uint64_t> rate_history_into(int seconds,std::span<uint64_t> output)const{
    const int samples=std::clamp(seconds,1,30)*10;
    if(output.size()<size_t(samples+1))return {};
    auto values=output.first(size_t(samples+1));size_t i=0;
    auto start=buckets.begin(),end=start;
    uint64_t sum=0;
    for(Time boundary=now/100-samples;boundary<now/100;++boundary){
      while(end!=buckets.end() && end->bin<boundary){sum+=end->count;++end;}
      while(start!=end && start->bin<boundary-10){sum-=start->count;++start;}
      values[i++]=sum;
    }
    values[i]=kps();
    return values;
  }
  std::vector<uint64_t> rate_history(int seconds)const{
    std::vector<uint64_t> values(size_t(std::clamp(seconds,1,30)*10+1));
    rate_history_into(seconds,values);return values;
  }
  Time last_hold_edge=-1;
  void hold_edge(Key& k,bool down,Time t,bool observed=true){
    last_hold_edge=std::max(last_hold_edge,t);
    if(down){
      k.holds.push_back({t,-1,observed});
      if(k.holds.size()>256){k.last_hold_evicted=k.holds.front().end;k.holds.pop_front();}
    }else if(!k.holds.empty()&&k.holds.back().end<0){
      auto& hold=k.holds.back();hold.end=std::max(hold.start,t);hold.observed&=observed;
    }
  }
  void seed(size_t i,bool down,Time t=-1) {
    if(i>=keys.size())return;
    auto& k=keys[i];
    if(k.down==down){
      if(down&&!k.holds.empty()&&k.holds.back().end<0)k.holds.back().observed=false;
      if(down&&!k.trails.empty()&&k.trails.back().end<0)k.trails.back().observed=false;
      return;
    }
    k.down=down;
    t=std::max(last_event,t<0?now:t);last_event=t;
    hold_edge(k,down,t,false);
    if(!down&&!k.trails.empty()&&k.trails.back().end<0){
      k.trails.back().end=t;k.trails.back().observed=false;
    }
  }
  void edge(size_t i,bool down,Time t,bool observed=true) {
    if(i>=keys.size()) return;
    auto& k=keys[i];
    if(k.down==down) return;
    // Presentation time is not a floor on delayed device timestamps.
    // Keep chronological ordering and reset boundaries independently.
    t=std::max(t,last_event);last_event=t;
    k.down=down;hold_edge(k,down,t,observed);
    if(down) {
      if(first<0) first=t;
      ++total; ++k.count;
      k.pressed_at=t;record_rate(t);rhythm.hit(i,t);
      presses.push_back(t);
      while(!presses.empty() && presses.front()<=t-1000) presses.pop_front();
      peak=std::max(peak,static_cast<uint64_t>(presses.size()));
      record_peak(t);
      k.trails.push_back({t,-1,observed});
      if(k.trails.size()>256) k.trails.pop_front();
    } else {
      k.released_at=t;
      if(!k.trails.empty() && k.trails.back().end<0){
        k.trails.back().end=t;k.trails.back().observed&=observed;
      }
    }
  }
  void advance(Time t,Time trail_ms) {
    now=std::max(t,now);prune_buckets(now);prune_peaks(now);rhythm.prune(now);
    while(!presses.empty() && presses.front()<=now-1000) presses.pop_front();
    for(auto& k:keys){
      while(!k.trails.empty() && k.trails.front().end>=0 && k.trails.front().end<=now-trail_ms) k.trails.pop_front();
      while(!k.holds.empty() && k.holds.front().end>=0 && k.holds.front().end<=now-12000) k.holds.pop_front();
    }
  }
  uint64_t kps() const {return presses.size();}
  double average() const {return first<0?0.0:1000.0*static_cast<double>(total)/std::max<Time>(1000,now-first);}
  HoldSummary hold_summary(size_t lane,int window_ms=12000)const{
    HoldSummary out;
    if(lane>=keys.size())return out;
    const auto& k=keys[lane];const auto cutoff=now-std::clamp(window_ms,2000,12000);
    out.truncated=k.last_hold_evicted>=0&&k.last_hold_evicted>cutoff;
    for(const auto& h:k.holds){
      if(h.start>now)continue;
      const auto end=h.end<0?now:std::min(now,h.end);
      out.occupied+=std::max<Time>(0,end-std::max(cutoff,h.start));
      if(h.end<0){out.current=now-h.start;out.observed_current=h.observed;}
      else if(h.observed&&h.end<=now&&h.end>cutoff){
        const auto duration=h.end-h.start;out.completed.add(double(duration));
        out.longest=std::max(out.longest,duration);
      }
    }
    return out;
  }
  InputAnalyticsSummary analytics_summary(AnalyticsPolicy policy={})const{
    InputAnalyticsSummary out;out.policy=policy.normalized();
    out.rhythm=rhythm.analytics(now,keys.size(),out.policy);
    out.rate=rhythm.responsive_rate(now,keys.size());
    for(size_t i=0;i<std::min(keys.size(),out.holds.size());++i)out.holds[i]=hold_summary(i,out.policy.window_ms);
    return out;
  }
  void release_all(Time t){for(size_t i=0;i<keys.size();++i) edge(i,false,t,false);}
  void reset(Time t) {
    presses.clear();buckets.clear();peak_buckets.clear();rhythm.reset(); total=peak=0; first=last_press=-1; now=t;last_event=t;
    last_hold_edge=-1;
    for(auto& k:keys){k.count=0;k.trails.clear();k.holds.clear();k.last_hold_evicted=-1;k.pressed_at=k.released_at=-1;
      if(k.down)hold_edge(k,true,t,false);
    }
  }
};
template<class Observe>
inline void apply_events(Model& model,std::vector<InputEvent>& events,Observe&& observe){
  std::stable_sort(events.begin(),events.end(),[](auto& a,auto& b){return a.time<b.time;});
  for(auto& event:events){
    const auto before=model.total;
    if(event.seed && event.down)model.seed(event.lane,true,event.time);
    else model.edge(event.lane,event.down,event.time,!event.seed);
    if(event.seed||model.total!=before)observe(event.lane,model.last_event,event.seed);
  }
}
inline void apply_events(Model& model,std::vector<InputEvent>& events){
  apply_events(model,events,[](size_t,Time,bool){});
}
}
