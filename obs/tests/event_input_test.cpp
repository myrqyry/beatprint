#include "event_input.hpp"
#include "game_presets.hpp"
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(int argc,char** argv){
 try{
  if(argc==2){
    // Explicit joystick-event transport probe, no key/event reading.
    auto identity=resolve_input("/dev/input",input_relative(argv[1],InputKind::Tablet),InputKind::Tablet);
    EventInput device;
    check(identity&&device.open(*identity)&&device.ready(),"real event descriptor and monotonic clock");
    device.close();check(!device.ready()&&device.descriptor()<0,"retire descriptor");
    std::cout<<"Real read-only event transport open, monotonic clock and close PASS\n";return 0;
  }
  auto z=event_binding("z"),physical=event_binding("KEY_Z");
  check(z&&z==physical&&z->code==KEY_Z,"physical key aliases");
  check(event_binding("Shift_L")==event_binding("shift"),"modifier aliases");
  check(event_binding("KP_7")->code==KEY_KP7,"numpad alias");
  for(const auto& [name,code]:std::vector<std::pair<std::string,unsigned>>{
      {"Caps_Lock",KEY_CAPSLOCK},{"Num_Lock",KEY_NUMLOCK},{"Scroll_Lock",KEY_SCROLLLOCK},
      {"Prior",KEY_PAGEUP},{"Next",KEY_PAGEDOWN},{"KP_Home",KEY_KP7},{"KP_Up",KEY_KP8},
      {"KP_Prior",KEY_KP9},{"KP_Left",KEY_KP4},{"KP_Begin",KEY_KP5},{"KP_Right",KEY_KP6},
      {"KP_End",KEY_KP1},{"KP_Down",KEY_KP2},{"KP_Next",KEY_KP3},{"KP_Insert",KEY_KP0},{"KP_Delete",KEY_KPDOT}}){
    auto binding=event_binding(name);
    if(!binding||binding->type!=EV_KEY||binding->code!=code)throw std::runtime_error("missing physical alias: "+name);
  }
  check(event_binding("Mouse2")->code==BTN_RIGHT&&event_binding("Mouse3")->code==BTN_MIDDLE,"conventional buttons");
  check(event_binding("XButton4")==event_binding("WheelUp"),"legacy wheel alias");
  check(!event_binding("Pad0")&&!event_binding("unknown binding"),"reject unsupported names");
  std::vector<EventCode> wanted{*z,*event_binding("WheelUp")};
  std::vector<EventEdge> edges;
  decode_event({{},EV_KEY,KEY_X,1},wanted,100,edges);
  check(edges.empty(),"unconfigured key discarded");
  decode_event({{},EV_KEY,KEY_Z,1},wanted,101,edges);
  decode_event({{},EV_KEY,KEY_Z,2},wanted,102,edges);
  decode_event({{},EV_KEY,KEY_Z,0},wanted,103,edges);
  check(edges.size()==2&&edges[0].down&&!edges[1].down&&edges[0].time==101,"repeat ignored and timestamp retained");
  edges.clear();
  decode_event({{},EV_REL,REL_WHEEL_HI_RES,120},wanted,104,edges);
  decode_event({{},EV_REL,REL_WHEEL,-1},wanted,104,edges);
  check(edges.empty(),"ignore high-resolution duplicate and unmatched direction");
  decode_event({{},EV_REL,REL_WHEEL,2},wanted,105,edges);
  check(edges.size()==4&&edges[0].down&&!edges[1].down&&edges[2].down&&!edges[3].down,"wheel detents count once each");
  bool syncing=false,disconnected=false;Time floor=0;size_t cursor=0;
  struct Step{int status;input_event e;};
  const std::vector<Step> stream{
    {0,{{0,100000},EV_KEY,KEY_Z,1}},
    {LIBEVDEV_READ_STATUS_SYNC,{{},EV_SYN,SYN_DROPPED,0}},
    {LIBEVDEV_READ_STATUS_SYNC,{{},EV_KEY,KEY_Z,0}},
    {LIBEVDEV_READ_STATUS_SYNC,{{},EV_REL,REL_WHEEL,10}},
    {-EAGAIN,{}},
    {0,{{0,150000},EV_KEY,KEY_Z,1}},
    {-EINTR,{}},{-ENODEV,{}}
  };
  auto recovered=collect_event_edges(syncing,floor,wanted,200,[&](unsigned flag,input_event& e){
    check((flag==LIBEVDEV_READ_FLAG_SYNC)==(cursor>=2&&cursor<=4),"sync flags");
    auto step=stream.at(cursor++);e=step.e;return step.status;
  },[](EventCode){return true;},[](EventCode){return false;},[&]{disconnected=true;});
  check(recovered.size()==3&&recovered[0].time==100&&recovered[1].seed&&!recovered[1].down&&
        recovered[2].down&&!recovered[2].seed&&recovered[2].time>=recovered[1].time&&disconnected&&!syncing,"loss recovery seeds held state, suppresses lost taps and handles disconnect");
  RelativeMotion motion;
  motion.configure({REL_DIAL,REL_WHEEL_HI_RES});
  motion.observe({{},EV_REL,REL_DIAL,12},100);
  motion.observe({{},EV_REL,REL_X,900},100);
  check(motion.sample(REL_DIAL).net==0,"relative packet not visible before SYN_REPORT");
  motion.observe({{},EV_SYN,SYN_REPORT,0},100);
  check(motion.sample(REL_DIAL).valid&&motion.sample(REL_DIAL).net==12&&motion.sample(REL_DIAL).travel==12&&!motion.sample(REL_X).valid,"only selected relative axis observed");
  motion.observe({{},EV_REL,REL_DIAL,-5},120);
  motion.observe({{},EV_REL,REL_DIAL,2},120);
  motion.observe({{},EV_SYN,SYN_REPORT,0},120);
  auto reverse=motion.sample(REL_DIAL);
  check(reverse.net==9&&reverse.travel==19&&reverse.delta==-3&&reverse.rate==-150,"signed net, absolute travel and packet rate");
  auto active_view=relative_display(reverse,120);
  check(active_view.state==RelativeDisplayState::negative&&active_view.rate_valid&&active_view.rate==-150,"fresh negative movement and packet rate");
  check(relative_display(reverse,299).rate_valid&&!relative_display(reverse,300).rate_valid,"rate expires at 180ms");
  check(relative_display(reverse,300).state==RelativeDisplayState::idle&&relative_display(reverse,300).net==9&&relative_display(reverse,300).travel==19,"idle preserves displacement and travel, not rate");
  check(relative_display(reverse,119).state==RelativeDisplayState::idle,"future timestamp cannot imply fresh motion");
  RelativeSamples previous{reverse,{}};
  check(relative_display_changed(previous,previous,299,300)&&!relative_display_changed(previous,previous,300,301),"one expiry invalidation and no idle churn");
  check(relative_display({},120).state==RelativeDisplayState::unavailable,"unavailable is distinct from stationary");
  auto ready=reverse;ready.at=-1;ready.net=ready.travel=0;
  check(relative_display(ready,120).state==RelativeDisplayState::ready,"valid channel before first report");
  auto balanced=reverse;balanced.delta=0;
  check(relative_display(balanced,120).state==RelativeDisplayState::balanced,"net-zero motion report is not idle");
  motion.observe({{},EV_REL,REL_DIAL,99},130);
  motion.gap();
  check(!motion.sample(REL_DIAL).valid,"loss invalidates position and incomplete packet");
  motion.resume();
  check(motion.sample(REL_DIAL).valid&&motion.sample(REL_DIAL).net==0&&motion.sample(REL_DIAL).epoch!=reverse.epoch,"loss starts a fresh continuity segment");
  motion.observe({{},EV_REL,REL_DIAL,7},150);motion.observe({{},EV_SYN,SYN_REPORT,0},150);
  check(motion.sample(REL_DIAL).net==7&&!motion.sample(REL_DIAL).rate_valid,"first packet has no rate");
  motion.configure({REL_WHEEL_HI_RES});check(!motion.sample(REL_DIAL).valid,"unrequested relative channels retired");
  motion.configure({REL_DIAL});check(motion.sample(REL_DIAL).net==0,"reattach does not replay old motion");
  // Exercise recovery through the actual libevdev read-policy seam.
  motion.configure({REL_DIAL});
  std::vector<Step> relative_stream{
    {0,{{0,100000},EV_REL,REL_DIAL,3}},{0,{{0,100000},EV_SYN,SYN_REPORT,0}},
    {0,{{0,110000},EV_REL,REL_DIAL,8}},
    {LIBEVDEV_READ_STATUS_SYNC,{{},EV_SYN,SYN_DROPPED,0}},
    {LIBEVDEV_READ_STATUS_SYNC,{{},EV_REL,REL_DIAL,99}},
    {-EAGAIN,{}},{0,{{0,210000},EV_REL,REL_DIAL,-4}},
    {0,{{0,210000},EV_SYN,SYN_REPORT,0}},{-EAGAIN,{}}
  };
  syncing=false;floor=0;cursor=0;
  auto relative_edges=collect_event_edges(syncing,floor,{},220,[&](unsigned,input_event& e){
    auto step=relative_stream.at(cursor++);e=step.e;return step.status;
  },[](EventCode){return true;},[](EventCode){return false;},[]{},&motion);
  check(relative_edges.empty()&&motion.sample(REL_DIAL).net==-4&&motion.sample(REL_DIAL).travel==4,"sync discard and resume preserve only post-loss motion without key edges");
  // Exercise every built-in game preset against the same decoder.
  for(auto& preset:game_presets)for(auto& binding:parse_bindings(preset.keys))
    if(!event_binding(binding.name))throw std::runtime_error("unresolved preset binding "+binding.name);
  std::cout<<"Physical bindings, configured-only event decode, repeat and wheel PASS\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
