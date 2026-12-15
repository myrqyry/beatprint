#pragma once
#include "layout.hpp"
#include "taiko_geometry.hpp"
#include "pointer_sample.hpp"
#include "axis_sample.hpp"
#include "relative_sample.hpp"
#include "companion_reaction.hpp"
#include <cmath>
#include <array>
namespace jkps {
struct CompanionLane {
  std::string label;
  uint32_t color=0xffc98b8b;
  bool down=false;
  Time pressed=-1;
  Time prior_press=-1;
  bool strike_observed=true;
  bool operator==(const CompanionLane&)const=default;
};
enum class AimHand {Off,Left,Right};
enum class AimDevice {Tablet,Mouse};
struct CompanionAim {
  AimHand hand=AimHand::Off;
  int x0=0,x1=100,y0=0,y1=100,rotation=0;
  AimDevice device=AimDevice::Tablet;
};
inline double aim_axis(double v,int lo,int hi){
  if(!std::isfinite(v))return .5;
  lo=std::clamp(lo,0,99);hi=std::clamp(hi,lo+1,100);
  return std::clamp((v*100-lo)/(hi-lo),0.,1.);
}
// Per-lane tokens: auto, L1..L4, R1..R4. Empty/invalid tokens use
// automatic assignment; bound parsing to the maximum 32 input lanes.
inline std::vector<int> parse_finger_map(const std::string& raw){
  std::vector<int> result;
  if(raw.size()>512||raw.empty())return result;
  size_t start=0;
  while(start<=raw.size()&&result.size()<32){
    auto end=raw.find(',',start);
    auto token=lower(trim(raw.substr(start,end==std::string::npos?end:end-start)));
    int finger=-1;
    if(token.size()==2&&(token[0]=='l'||token[0]=='r')&&token[1]>='1'&&token[1]<='4')
      finger=(token[0]=='r'?4:0)+token[1]-'1';
    result.push_back(finger);
    if(end==std::string::npos)break;
    start=end+1;
  }
  return result;
}
enum class ControllerAppearance {automatic,grid,expanded,taiko};
enum class ControllerFinish {classic,pearl,neon};
inline ControllerAppearance controller_appearance(std::string_view value){
  return value=="grid"?ControllerAppearance::grid:value=="expanded"?ControllerAppearance::expanded:value=="taiko"?ControllerAppearance::taiko:ControllerAppearance::automatic;
}
inline ControllerFinish controller_finish(std::string_view value){
  return value=="pearl"?ControllerFinish::pearl:value=="neon"?ControllerFinish::neon:ControllerFinish::classic;
}
struct CompanionInput {
  Layout layout;
  std::vector<CompanionLane> lanes;
  std::string deck="keys";
  ControllerAppearance appearance=ControllerAppearance::automatic;
  ControllerFinish finish=ControllerFinish::classic;
  AxisSamples axes;
  bool analog=false,relative_enabled=false;
  RelativeSamples relative;
  std::array<int,2> counts_per_turn{120,120};
  uint32_t accent=0xffc98b8b;
  Time last_activity=-1;
  CompanionPointer pointer,mouse;
  CompanionAim aim;
  bool fingers=false;
  int expression=0;
  std::vector<int> finger_map;
  ReactionSample game;
  CompanionReaction reaction;
};
struct CompanionRect{double x,y,w,h;bool operator==(const CompanionRect&)const=default;};
inline std::vector<CompanionRect> companion_deck(const Layout& layout,AimHand hand=AimHand::Off){
  const double start=hand==AimHand::Left?182.:14.;
  const double cw=(hand==AimHand::Off?332.:164.)/std::max(1,layout.cols),ch=92./std::max(1,layout.rows);
  const double pad=std::min({3.,cw*.10,ch*.10});
  std::vector<CompanionRect> r;r.reserve(layout.slots.size());
  for(auto s:layout.slots)r.push_back({start+s.x*cw+pad,206+s.y*ch+pad,s.span*cw-2*pad,ch-2*pad});
  return r;
}
struct CompanionPaw {int lane=-1;double press=0;bool aiming=false;double x=.5,y=.5;};
// Only the explicit labels used by the guitar preset receive a
// specialized role. Unknown labels retain normal spatial assignment.
inline int guitar_strum_direction(std::string_view label){
  if(label=="STR ↑"||label=="STR UP"||label=="Strum up")return -1;
  if(label=="STR ↓"||label=="STR DOWN"||label=="Strum down")return 1;
  return 0;
}
inline bool guitar_fret(std::string_view label){
  return label=="GREEN"||label=="RED"||label=="YELLOW"||label=="BLUE"||label=="ORANGE";
}
inline double controller_attack(Time age){
  if(age<0||age>=180)return 0.;
  const double t=double(age)/180.;
  return (1-t)*(1-t)*(1+2*t);
}
inline bool guitar_prop(const CompanionInput& in){
  if(in.deck!="guitar"||in.appearance==ControllerAppearance::grid||in.fingers||in.aim.hand!=AimHand::Off||in.lanes.size()!=9||
     in.layout.slots.size()!=9||in.layout.cols!=5||in.layout.rows!=2)return false;
  constexpr std::array<std::string_view,9> names{"GREEN","RED","YELLOW","BLUE","ORANGE","STR ↑","STR ↓","STAR","WHAMMY"};
  constexpr std::array<Slot,9> slots{{{0,0,1},{1,0,1},{2,0,1},{3,0,1},{4,0,1},{0,1,1},{1,1,1},{2,1,1},{3,1,2}}};
  for(size_t i=0;i<names.size();++i)if(in.lanes[i].label!=names[i]||in.layout.slots[i]!=slots[i])return false;
  return true;
}
template<size_t N>
inline bool canonical_controller(const CompanionInput& in,const std::array<std::string_view,N>& labels,const std::array<Slot,N>& slots,int cols,int rows){
  if(in.layout.cols!=cols||in.layout.rows!=rows||in.lanes.size()!=N||in.layout.slots.size()!=N)return false;
  for(size_t i=0;i<N;++i)if(in.lanes[i].label!=labels[i]||in.layout.slots[i]!=slots[i])return false;
  return true;
}
inline bool taiko_prop(const CompanionInput& in){
  return in.deck=="drums"&&in.appearance==ControllerAppearance::taiko&&!in.fingers&&
    in.aim.hand==AimHand::Off&&taiko_layout(in.layout,in.lanes);
}
// Infer only a recent observed same-hand interval. Near-simultaneous
// hits are a chord, not a roll tempo. A lower bound retains visible
// recovery at the normal 30 Hz active Companion cadence.
inline Time taiko_recovery(const CompanionInput& in,size_t lane,Time now){
  if(lane>=4||in.lanes.size()!=4)return 180;
  const size_t first=lane<2?0:2;
  std::array<Time,4> times{-1,-1,-1,-1};
  for(size_t i=0;i<2;++i){
    const auto& k=in.lanes[first+i];
    if(!k.strike_observed||k.pressed<0||k.pressed>now)continue;
    times[i*2]=k.pressed;
    if(k.prior_press>=0&&k.prior_press<k.pressed)times[i*2+1]=k.prior_press;
  }
  const auto latest=*std::max_element(times.begin(),times.end());
  if(latest<0||now-latest>=240)return 180;
  Time previous=-1;
  for(auto t:times)if(t>=0&&latest-t>20)previous=std::max(previous,t);
  if(previous<0)return 180;
  return std::clamp<Time>(latest-previous,55,180);
}
inline double taiko_strike_attack(const CompanionInput& in,size_t lane,Time now){
  if(lane>=in.lanes.size())return 0.;
  const auto& key=in.lanes[lane];
  if(!key.strike_observed||key.pressed<0||key.pressed>now)return 0.;
  const double t=double(now-key.pressed)/taiko_recovery(in,lane,now);
  if(t>=1)return 0.;
  return (1-t)*(1-t)*(1+2*t);
}
inline CompanionPaw taiko_paw(const CompanionInput& in,int side,Time now){
  CompanionPaw out;
  if(in.lanes.size()!=4)return out;
  const size_t first=side<0?0:2;
  Time latest=-1;
  for(size_t i=first;i<first+2;++i){
    const auto& k=in.lanes[i];
    if(k.strike_observed&&k.pressed>=0&&k.pressed<=now&&now-k.pressed<240&&k.pressed>latest){
      latest=k.pressed;out={int(i),taiko_strike_attack(in,i,now)};
    }
  }
  return out;
}
struct TaikoStick {double grip_x,grip_y,tip_x,tip_y;};
inline TaikoStick taiko_stick(int lane,int side,double attack){
  const double x=lane>=0&&lane<4?taiko_targets[size_t(lane)]:taiko_targets[side<0?1:2];
  attack=std::clamp(attack,0.,1.);
  return {x+side*29,taiko_cy-32-14*(1-attack),x,taiko_cy-18*(1-attack)};
}
inline TaikoStick taiko_hand_stick(const CompanionInput& in,int side,Time now){
  const auto paw=taiko_paw(in,side,now);
  auto stick=taiko_stick(paw.lane,side,paw.press);
  if(paw.lane>=0){
    const auto age=now-in.lanes[size_t(paw.lane)].pressed;
    const auto recovery=taiko_recovery(in,size_t(paw.lane),now);
    // Once lifted, return toward the neutral inner face instead of
    // snapping sideways when the latest lane leaves the pose window.
    const double t=std::clamp(double(age-recovery)/double(240-recovery),0.,1.);
    const double blend=t*t*(3-2*t);
    const auto rest=taiko_stick(-1,side,0);
    stick.grip_x=std::lerp(stick.grip_x,rest.grip_x,blend);
    stick.tip_x=std::lerp(stick.tip_x,rest.tip_x,blend);
  }
  return stick;
}
inline std::vector<CompanionRect> controller_rects(const CompanionInput& in){
  if(taiko_prop(in)){
    std::vector<CompanionRect> targets;targets.reserve(4);
    for(double x:taiko_targets)targets.push_back({x-6,taiko_cy-4,12,10});
    return targets;
  }
  if(in.appearance==ControllerAppearance::expanded&&in.deck=="arcade"&&!in.fingers&&in.aim.hand==AimHand::Off){
    constexpr std::array<std::string_view,10> usc{"VOL L−","VOL L+","VOL R−","VOL R+","BT A","BT B","BT C","BT D","FX L","FX R"};
    constexpr std::array<Slot,10> usc_slots{{{0,0,1},{1,0,1},{2,0,1},{3,0,1},{0,1,1},{1,1,1},{2,1,1},{3,1,1},{0,2,2},{2,2,2}}};
    if(canonical_controller(in,usc,usc_slots,4,3))
      return {{16,218,31,64},{47,218,31,64},{282,218,31,64},{313,218,31,64},
        {88,225,42,38},{135,225,42,38},{182,225,42,38},{229,225,42,38},{88,270,89,23},{182,270,89,23}};
    constexpr std::array<std::string_view,9> iidx{"SCR−","SCR+","1","2","3","4","5","6","7"};
    constexpr std::array<Slot,9> iidx_slots{{{0,0,1},{0,1,1},{1,1,1},{2,0,1},{3,1,1},{4,0,1},{5,1,1},{6,0,1},{7,1,1}}};
    if(canonical_controller(in,iidx,iidx_slots,8,2))
      return {{15,210,83,43},{15,253,83,43},{106,254,29,41},{140,210,29,39},{174,254,29,41},
        {208,210,29,39},{242,254,29,41},{276,210,29,39},{310,254,29,41}};
  }
  if(!guitar_prop(in))return companion_deck(in.layout,in.aim.hand);
  return {{35,238,29,28},{70,238,29,28},{105,238,29,28},{140,238,29,28},{175,238,29,28},
          {233,225,41,20},{233,248,41,20},{284,216,42,19},{280,276,55,18}};
}
// Keyboard-direction visualization, not a sampled encoder position.
struct RotaryPose {
  int negative=-1,positive=-1,lane=-1,direction=0;
  bool scratch=false,measured=false,encoder=false;
  double angle=0;
};
inline std::array<RotaryPose,2> rotary_pose(const CompanionInput& in,Time now){
  std::array<RotaryPose,2> out{};
  if(in.deck!="arcade"||in.appearance==ControllerAppearance::grid||in.fingers||in.aim.hand!=AimHand::Off)return out;
  for(size_t side=0;side<2;++side){
    auto& r=out[side];
    int scratch_neg=-1,scratch_pos=-1;
    bool duplicate=false;
    auto assign=[&](int& index,int value){if(index>=0)duplicate=true;index=value;};
    for(size_t i=0;i<in.lanes.size()&&i<in.layout.slots.size();++i){
      const auto& label=in.lanes[i].label;
      if(label==(side?"VOL R−":"VOL L−")||label==(side?"VOL R-":"VOL L-"))assign(r.negative,int(i));
      else if(label==(side?"VOL R+":"VOL L+"))assign(r.positive,int(i));
      else if(!side&&(label=="SCR−"||label=="SCR-"))assign(scratch_neg,int(i));
      else if(!side&&label=="SCR+")assign(scratch_pos,int(i));
    }
    if(!side&&r.negative<0&&r.positive<0&&scratch_neg>=0&&scratch_pos>=0){
      r.negative=scratch_neg;r.positive=scratch_pos;r.scratch=true;
    }
    if(duplicate||r.negative<0||r.positive<0){r={};continue;}
    const auto a=in.layout.slots[size_t(r.negative)],b=in.layout.slots[size_t(r.positive)];
    const bool adjacent=(a.y==b.y&&(a.x+a.span==b.x||b.x+b.span==a.x))||
      (a.x==b.x&&a.span==b.span&&std::abs(a.y-b.y)==1);
    if(!adjacent){r={};continue;}
    const auto& neg=in.lanes[size_t(r.negative)];const auto& pos=in.lanes[size_t(r.positive)];
    r.lane=r.negative;
    if(in.relative_enabled&&in.relative[side].valid){
      const auto& sample=in.relative[side];
      r.encoder=true;
      const auto counts=std::clamp(in.counts_per_turn[side],1,65536);
      r.angle=6.283185307179586*double(sample.net%counts)/counts;
      if(relative_recent(sample,now)){
        r.direction=(sample.delta>0)-(sample.delta<0);
        if(r.direction>0)r.lane=r.positive;
      }
      continue;
    }
    if(in.analog&&size_t(r.negative)<in.axes.size()&&size_t(r.positive)<in.axes.size()){
      const auto a=in.axes[size_t(r.negative)],b=in.axes[size_t(r.positive)];
      if(a.valid()&&b.valid()&&a.axis==b.axis&&a.direction==-b.direction&&a.raw==b.raw){
        const double v=normalize_pad_axis(b.raw)*b.direction;
        r.measured=true;r.direction=(v>0)-(v<0);r.lane=v>0?r.positive:r.negative;
        // Bounded visual deflection, not measured angular position.
        r.angle=v*2.09439510239;continue;
      }
    }
    if(neg.down&&pos.down)continue;
    int direction=neg.down?-1:pos.down?1:0;
    if(!direction){
      const auto newest=std::max(neg.pressed,pos.pressed);
      if(newest>=0&&now>=newest&&now-newest<180&&neg.pressed!=pos.pressed)direction=neg.pressed>pos.pressed?-1:1;
    }
    if(!direction)continue;
    r.direction=direction;r.lane=direction<0?r.negative:r.positive;
    const auto& lane=in.lanes[size_t(r.lane)];
    const auto age=lane.pressed>=0&&now>=lane.pressed?now-lane.pressed:0;
    r.angle=direction*(lane.down?(.45+6.283185307*double(age%900)/900.):.85*controller_attack(age));
  }
  return out;
}
enum class ControllerGestureKind {ordinary,stick,strum,button};
struct ControllerGesture {
  ControllerGestureKind kind=ControllerGestureKind::ordinary;
  double attack=0;
  int direction=0;
};
inline ControllerGesture controller_gesture(const CompanionInput& in,const CompanionPaw& paw,Time now,int side){
  if(in.fingers||in.aim.hand!=AimHand::Off)return {};
  const auto* lane=paw.lane>=0&&size_t(paw.lane)<in.lanes.size()?&in.lanes[size_t(paw.lane)]:nullptr;
  const double attack=lane&&lane->pressed>=0?controller_attack(now-lane->pressed):0.;
  if(in.deck=="drums")return {ControllerGestureKind::stick,attack,side};
  if(in.deck=="arcade"&&lane)return {ControllerGestureKind::button,paw.press,side};
  if(in.deck=="guitar"&&side>0&&lane){
    if(auto direction=guitar_strum_direction(lane->label))return {ControllerGestureKind::strum,attack,direction};
  }
  return {};
}
struct CompanionPose {
  CompanionPaw left,right;
  std::array<CompanionPaw,4> left_fingers{},right_fingers{};
  double expression=0;
  double lean=0,energy=0,blink=0;
  bool sleep=false;
  unsigned held=0;
};
inline CompanionPose companion_pose(const CompanionInput& in,Time now,Time since,bool allow_sleep=true){
  CompanionPose pose;
  Time latest=std::max(since,in.last_activity),left_time=-1,right_time=-1;
  double sum=0,weighted=0;
  std::array<unsigned,2> automatic{};
  const bool instrument=guitar_prop(in);
  const auto rotary=rotary_pose(in,now);
  for(size_t i=0;i<in.lanes.size();++i){
    const auto& k=in.lanes[i];
    latest=std::max(latest,k.pressed);
    if(k.down){++pose.held;latest=now;}
    const double age=k.pressed<0?1.:std::clamp(double(now-k.pressed)/240.,0.,1.);
    double press=k.down?1.:(1-age)*(1-age);
    const double x=i<in.layout.slots.size()?(in.layout.slots[i].x+in.layout.slots[i].span*.5)/std::max(1,in.layout.cols):(i+.5)/in.lanes.size();
    bool left=in.aim.hand==AimHand::Right||(in.aim.hand==AimHand::Off&&x<=.5);
    if(in.deck=="guitar"&&!in.fingers&&in.aim.hand==AimHand::Off){
      if(guitar_strum_direction(k.label)||(instrument&&(k.label=="STAR"||k.label=="WHAMMY")))left=false;
      else if(guitar_fret(k.label))left=true;
    }
    for(size_t side=0;side<rotary.size();++side)
      if(rotary[side].lane>=0&&(int(i)==rotary[side].negative||int(i)==rotary[side].positive))left=side==0;
    int assignment=i<in.finger_map.size()?in.finger_map[i]:-1;
    if(assignment<0||assignment>7||
       (in.aim.hand==AimHand::Right&&assignment>=4)||(in.aim.hand==AimHand::Left&&assignment<4))
      assignment=(left?0:4)+int(automatic[left?0:1]++%4);
    if(press<=0)continue;
    if(in.fingers){
      auto& finger=assignment<4?pose.left_fingers[assignment]:pose.right_fingers[assignment-4];
      const bool old_held=finger.lane>=0&&in.lanes[size_t(finger.lane)].down;
      if(finger.lane<0||(k.down&&!old_held)||(k.down==old_held&&k.pressed>in.lanes[size_t(finger.lane)].pressed))
        finger={int(i),press};
    }
    auto& paw=left?pose.left:pose.right;
    auto& stamp=left?left_time:right_time;
    if(paw.lane<0||k.pressed>stamp){paw={int(i),press};stamp=k.pressed;}
    sum+=press;weighted+=(x-.5)*press;
  }
  for(size_t side=0;side<rotary.size();++side)if(rotary[side].encoder){
    const auto& sample=in.relative[side];
    latest=std::max(latest,sample.at);
    if(rotary[side].direction){
      auto& paw=side?pose.right:pose.left;
      paw={rotary[side].lane,1.};
      sum+=.7;weighted+=side?.25:-.25;
    }
  }
  pose.energy=std::min(1.,sum*.5);
  pose.lean=sum>0?weighted/sum*2:0.;
  if(in.aim.hand!=AimHand::Off){
    latest=std::max(latest,in.pointer.activity);
    if(in.pointer.ready&&in.pointer.present){
      auto& paw=in.aim.hand==AimHand::Left?pose.left:pose.right;
      double x=aim_axis(in.pointer.x,in.aim.x0,in.aim.x1),y=aim_axis(in.pointer.y,in.aim.y0,in.aim.y1);
      switch(in.aim.rotation){
        case 90:{const auto old=x;x=1-y;y=old;break;}
        case 180:x=1-x;y=1-y;break;
        case 270:{const auto old=x;x=y;y=1-old;break;}
        default:break;
      }
      paw={-1,in.pointer.touch&&std::isfinite(in.pointer.pressure)?std::clamp(in.pointer.pressure,0.,1.):0.,true,x,y};
      latest=now;pose.lean=(x-.5)*.7;
      pose.energy=std::max(pose.energy,.25+paw.press*.5);
    }
  }
  if(in.reaction.active(now))latest=now;
  pose.sleep=allow_sleep&&!pose.held&&now-latest>=12000;
  pose.expression=pose.sleep?0:std::clamp(in.expression/100.,0.,1.)*pose.energy;
  const double phase=double(std::max<Time>(0,now-since)%4700);
  pose.blink=pose.sleep?1.:phase<180?std::sin(3.141592653589793*phase/180):0.;
  return pose;
}
}
