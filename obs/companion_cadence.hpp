#pragma once
#include "companion.hpp"

namespace jkps {
enum class CompanionCadence {active,awake,asleep};
inline CompanionCadence companion_cadence(bool keys_active,bool aiming,const CompanionReaction& reaction,
                                           Time now,Time latest,bool allow_sleep){
  if(keys_active||aiming||(reaction.active(now)&&reaction.kind!=ReactionKind::rest))
    return CompanionCadence::active;
  if(allow_sleep&&!reaction.active(now)&&now-latest>=12000)
    return CompanionCadence::asleep;
  return CompanionCadence::awake;
}
inline bool companion_feed_changed(const CompanionInput& before,const CompanionInput& after,const CompanionAim& aim,bool show_axes=false,bool show_relative=false){
  return (show_relative&&before.relative!=after.relative)||(show_axes&&before.axes!=after.axes)||before.lanes!=after.lanes||before.layout.slots!=after.layout.slots||
    before.layout.cols!=after.layout.cols||before.layout.rows!=after.layout.rows||
    before.deck!=after.deck||before.accent!=after.accent||before.last_activity!=after.last_activity||
    (aim.hand!=AimHand::Off&&(aim.device==AimDevice::Mouse?before.mouse!=after.mouse:before.pointer!=after.pointer));
}
struct CompanionSchedule {
  std::optional<CompanionCadence> previous;
  bool transition(CompanionCadence current)const{return previous!=current;}
  bool request(CompanionCadence current,Time now,Time last_draw){
    const bool changed=transition(current);previous=current;
    const int interval=current==CompanionCadence::active?33:current==CompanionCadence::awake?100:250;
    return changed||last_draw<0||now-last_draw>=interval;
  }
};
}
