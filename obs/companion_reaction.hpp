#pragma once
#include "director_policy.hpp"
#include <cmath>
namespace jkps {
enum class ReactionKind {none,milestone,miss,slider_break,rest,results};
struct ReactionSample {
  Activity activity=Activity::unknown;
  std::string map;
  uint64_t epoch=0;
  std::optional<double> time,combo,misses,slider_breaks;
  std::optional<bool> in_break;
  bool operator==(const ReactionSample&)const=default;
};
struct CompanionReaction {
  ReactionKind kind=ReactionKind::none;
  int64_t started=-1,until=-1;
  int value=0;
  bool active(int64_t now)const{return kind!=ReactionKind::none&&now>=started&&(kind==ReactionKind::rest||now<until);}
  bool operator==(const CompanionReaction&)const=default;
};
struct ReactionPolicy {
  int combo_step=100,duration_percent=100;
  bool milestone=true,miss=true,slider_break=true,rest=true,results=true;
  bool operator==(const ReactionPolicy&)const=default;
};
// One bounded observation per source, not a queue of reconstructed hits.
class ReactionTracker {
  std::optional<ReactionSample> previous;
  CompanionReaction reaction;
  int highest=0;
  ReactionPolicy policy;
  int combo_bucket(const ReactionSample& s)const{
    const auto combo=s.combo.value_or(0);
    return std::isfinite(combo)?int(std::clamp(combo,0.,10000000.))/policy.combo_step:0;
  }
  static bool fell(const auto& a,const auto& b){return a&&b&&*a<*b;}
  static bool rose(const auto& a,const auto& b){return a&&b&&*a>*b;}
public:
  void reset(){*this=ReactionTracker{};}
  CompanionReaction observe(const ReactionSample& s,int64_t now,ReactionPolicy next={}){
    next.combo_step=std::clamp(next.combo_step,25,1000);
    next.duration_percent=std::clamp(next.duration_percent,50,200);
    if(next!=policy){reset();policy=next;}
    if(s.activity==Activity::unknown||s.map.empty()||!s.epoch){reset();return {};}
    if(!previous||previous->map!=s.map||previous->epoch!=s.epoch){
      previous=s;highest=combo_bucket(s);reaction={};return reaction;
    }
    const auto old=*previous;previous=s;
    if(!reaction.active(now))reaction={};
    auto emit=[&](ReactionKind kind,int64_t duration,int value=0){reaction={kind,now,now+duration*policy.duration_percent/100,value};};
    if(s.activity!=Activity::playing){
      if(s.activity==Activity::results&&old.activity==Activity::playing){reaction={};if(policy.results)emit(ReactionKind::results,2500);}
      else if(s.activity!=Activity::results)reaction={};
      return reaction;
    }
    if(old.activity!=Activity::playing||(s.time&&old.time&&*s.time<*old.time-500)||
       fell(s.misses,old.misses)||fell(s.slider_breaks,old.slider_breaks)){
      highest=combo_bucket(s);reaction={};return reaction;
    }
    const int bucket=combo_bucket(s);
    const bool milestone=policy.milestone&&s.combo&&old.combo&&bucket>highest;
    highest=std::max(highest,bucket);
    if(policy.rest&&s.in_break==true){
      if(reaction.kind!=ReactionKind::rest)emit(ReactionKind::rest,1000);

    }else{
      if(reaction.kind==ReactionKind::rest)reaction={};
      if(policy.miss&&rose(s.misses,old.misses))emit(ReactionKind::miss,1000);
      else if(policy.slider_break&&rose(s.slider_breaks,old.slider_breaks))emit(ReactionKind::slider_break,1000);
      else if(milestone&&reaction.kind!=ReactionKind::miss&&reaction.kind!=ReactionKind::slider_break)
        emit(ReactionKind::milestone,1500,bucket*policy.combo_step);
    }
    return reaction;
  }
};
}
