#pragma once
#include "director_policy.hpp"
#include <deque>
#include <utility>
namespace jkps {
// All values describe captured physical presses, not game judgments.
struct PracticeStats {
  uint64_t presses=0,peak1=0,peak3=0,pairs=0,switches=0;
  bool operator==(const PracticeStats&)const=default;
};
struct PracticeObservation {
  Activity activity=Activity::unknown;
  std::string map,mods;
  int mode=-1;
  uint64_t epoch=0;
  std::optional<double> time;
  bool valid()const{return epoch&&!map.empty()&&activity!=Activity::unknown;}
};
struct PracticeView {
  PracticeStats session,attempt,best;
  unsigned completed=0;
  bool active=false,eligible=false,has_attempt=false;
  bool operator==(const PracticeView&)const=default;
};
class PracticeCounter {
  struct Bin {int64_t at;uint64_t count;};
  std::deque<Bin> bins,short_bins;
  uint64_t count1=0,count3=0;
  int64_t last=-1;
  size_t lane=0;
public:
  PracticeStats stats;
  void gap(){bins.clear();short_bins.clear();count1=count3=0;last=-1;}
  void press(size_t next,int64_t at){
    if(last>=0)at=std::max(at,last);
    // At most 3000 distinct integer-millisecond bins. Each bin
    // enters and leaves its rolling window once.
    if(last>=0){
      const auto dt=at-last;
      if(dt>20&&dt<=250){++stats.pairs;if(lane!=next)++stats.switches;}
    }
    while(!short_bins.empty()&&short_bins.front().at<=at-1000){count1-=short_bins.front().count;short_bins.pop_front();}
    while(!bins.empty()&&bins.front().at<=at-3000){count3-=bins.front().count;bins.pop_front();}
    if(!bins.empty()&&bins.back().at==at)++bins.back().count;
    else bins.push_back({at,1});
    if(!short_bins.empty()&&short_bins.back().at==at)++short_bins.back().count;
    else short_bins.push_back({at,1});
    ++count1;++count3;++stats.presses;
    stats.peak1=std::max(stats.peak1,count1);stats.peak3=std::max(stats.peak3,count3);
    last=at;lane=next;
  }
};
class PracticeTracker {
  struct Key {
    std::string map,mods;
    int mode=-1;
    bool operator==(const Key&)const=default;
  };
  struct Record {Key key;PracticeStats best;unsigned count=0;};
  std::deque<Record> records;
  PracticeCounter session,attempt;
  PracticeObservation previous;
  Key current;
  bool active=false,eligible=false,has_attempt=false;
  int64_t started=-1;
  static Key key(const PracticeObservation& o){return {o.map,o.mods,o.mode};}
  void begin(const PracticeObservation& o,bool complete,int64_t now){
    current=key(o);attempt={};active=has_attempt=true;eligible=complete;started=now;
  }
  void save(){
    if(!eligible||!attempt.stats.presses)return;
    auto it=std::find_if(records.begin(),records.end(),[&](const auto& r){return r.key==current;});
    Record r{current,{},0};
    if(it!=records.end()){r=std::move(*it);records.erase(it);}
    // Keep independent records, not a fabricated combined best attempt.
    r.best.peak1=std::max(r.best.peak1,attempt.stats.peak1);
    r.best.peak3=std::max(r.best.peak3,attempt.stats.peak3);
    if(r.count<UINT32_MAX)++r.count;
    records.push_back(std::move(r));if(records.size()>32)records.pop_front();
  }
public:
  void reset(){*this=PracticeTracker{};}
  void gap(){session.gap();attempt.gap();eligible=false;}
  void observe(const PracticeObservation& o,int64_t now){
    if(!o.valid()){
      active=eligible=false;previous={};return;
    }
    const bool continuous=previous.valid()&&previous.epoch==o.epoch;
    const bool same=continuous&&key(previous)==key(o);
    if(o.activity==Activity::playing){
      const bool rewind=same&&previous.activity==Activity::playing&&o.time&&previous.time&&*o.time<*previous.time-500;
      if(!active||!same||rewind)
        begin(o,rewind||(continuous&&previous.activity!=Activity::playing),now);
    }else if(active){
      // tosu does not expose play mods in its results snapshot.
      // Match the observed attempt identity, rejecting contradictory
      // metadata but allowing fields omitted by the provider.
      const bool same_result=continuous&&o.map==current.map&&
        (o.mode<0||current.mode<0||o.mode==current.mode)&&
        (o.mods.empty()||o.mods==current.mods);
      if(same_result&&o.activity==Activity::results)save();
      active=eligible=false;
    }
    previous=o;
  }
  void press(size_t lane,int64_t at){session.press(lane,at);if(active&&at>=started)attempt.press(lane,at);}
  PracticeView view()const{
    PracticeView v{session.stats,attempt.stats,{},0,active,eligible,has_attempt};
    for(const auto& r:records)if(r.key==current){v.best=r.best;v.completed=r.count;break;}
    return v;
  }
};
}
