#pragma once
#include "character.hpp"
#include "companion.hpp"

namespace jkps {
enum class MouthShape {neutral,focus,smile,surprise,rest,sleep};
struct CharacterMotion {
  double bob=0,ear_sway=0,tail_sway=0,breath=0,mouth_amount=0;
  MouthShape mouth=MouthShape::neutral;
  bool operator==(const CharacterMotion&)const=default;
};
// Pure timestamp-driven presentation. No extra timers or random state.
inline CharacterMotion character_motion(Species species,const CompanionPose& pose,
                                         const CompanionReaction& reaction,Time now,Time since){
  CharacterMotion m;
  constexpr double tau=6.283185307179586;
  const double t=double(std::max<Time>(0,now-since));
  const double idle=pose.sleep?1.:std::clamp(1.-pose.energy*4.,0.,1.);
  auto wave=[&](double period,double phase=0.){return std::sin(tau*std::fmod(t,period)/period+phase);};
  const double slow=pose.sleep?1.7:1.;
  switch(species){
    case Species::cat:m.bob=1.8*wave(3200*slow);m.ear_sway=.065*wave(2100*slow);m.tail_sway=wave(2500*slow);break;
    case Species::rabbit:m.bob=1.5*wave(2700*slow);m.ear_sway=.11*wave(1600*slow);m.tail_sway=.5*wave(2100*slow);break;
    case Species::fox:m.bob=1.8*wave(3400*slow);m.ear_sway=.075*wave(2400*slow);m.tail_sway=wave(3200*slow);break;
    case Species::bear:m.bob=2.5*wave(3900*slow);m.ear_sway=.03*wave(3400*slow);break;
    case Species::frog:m.bob=1.4*wave(2300*slow);m.breath=.5+.5*wave(2100*slow);break;
    case Species::axolotl:m.bob=1.6*wave(3800*slow);m.ear_sway=.13*wave(1800*slow);m.tail_sway=wave(2800*slow);break;
    case Species::robot:m.bob=.65*wave(2900*slow);m.ear_sway=.035*wave(1900*slow);m.breath=.5+.5*wave(1600*slow);break;
  }
  m.bob*=idle;m.ear_sway*=idle;m.tail_sway*=idle;m.breath*=idle;
  if(pose.sleep){m.mouth=MouthShape::sleep;m.mouth_amount=.5+.5*wave(3400);}
  else if(reaction.active(now)){
    m.mouth_amount=std::clamp(double(reaction.until-now)/std::max<int64_t>(1,reaction.until-reaction.started),0.,1.);
    switch(reaction.kind){
      case ReactionKind::milestone:case ReactionKind::results:m.mouth=MouthShape::smile;break;
      case ReactionKind::miss:case ReactionKind::slider_break:m.mouth=MouthShape::surprise;break;
      case ReactionKind::rest:m.mouth=MouthShape::rest;m.mouth_amount=1.;break;
      default:break;
    }
  }else if(pose.expression>.1){m.mouth=MouthShape::focus;m.mouth_amount=pose.expression;}
  return m;
}
}
