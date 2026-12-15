#pragma once
#include "device_identity.hpp"
#include "overlay_model.hpp"
#include "layout.hpp"
#include "input_clock.hpp"
#include "relative_motion.hpp"
#include <libevdev/libevdev.h>
#include <linux/input.h>
#include <fcntl.h>
#include <time.h>
#include <cerrno>
#include <cctype>
#include <map>

namespace jkps {
// Linux physical codes, not compositor keysyms. Only explicitly selected
// event devices are opened, and only configured lane transitions are emitted.
struct EventCode {
  unsigned type,code;
  int direction=0;
  bool operator==(const EventCode&)const=default;
  bool mouse()const{return type==EV_REL||(code>=BTN_MOUSE&&code<=BTN_TASK);}
};
inline std::optional<EventCode> event_binding(const std::string& input){
  auto s=lower(input);
  constexpr unsigned buttons[]={BTN_LEFT,BTN_RIGHT,BTN_MIDDLE,BTN_SIDE,BTN_EXTRA,BTN_FORWARD,BTN_BACK,BTN_TASK};
  if(s.starts_with("mouse")){
    auto n=number(s.substr(5),1,8);
    if(n)return EventCode{EV_KEY,buttons[*n-1]};
    return {};
  }
  if(s=="wheelup"||s=="xbutton4")return EventCode{EV_REL,REL_WHEEL,1};
  if(s=="wheeldown"||s=="xbutton5")return EventCode{EV_REL,REL_WHEEL,-1};
  if(s=="wheelleft"||s=="xbutton6")return EventCode{EV_REL,REL_HWHEEL,-1};
  if(s=="wheelright"||s=="xbutton7")return EventCode{EV_REL,REL_HWHEEL,1};
  if(s=="xbutton1")return EventCode{EV_KEY,BTN_LEFT};
  if(s=="xbutton2")return EventCode{EV_KEY,BTN_MIDDLE};
  if(s=="xbutton3")return EventCode{EV_KEY,BTN_RIGHT};
  if(s=="xbutton8")return EventCode{EV_KEY,BTN_SIDE};
  if(s=="xbutton9")return EventCode{EV_KEY,BTN_EXTRA};
  if(s=="xbutton10")return EventCode{EV_KEY,BTN_FORWARD};
  if(s=="xbutton11")return EventCode{EV_KEY,BTN_BACK};
  if(s=="xbutton12")return EventCode{EV_KEY,BTN_TASK};
  static const std::map<std::string,std::string> aliases{
    {"return","enter"},{"esc","esc"},{"escape","esc"},{"shift","leftshift"},{"shift_l","leftshift"},{"shift_r","rightshift"},
    {"ctrl","leftctrl"},{"control","leftctrl"},{"control_l","leftctrl"},{"control_r","rightctrl"},
    {"alt","leftalt"},{"alt_l","leftalt"},{"alt_r","rightalt"},{"super_l","leftmeta"},{"super_r","rightmeta"},
    {"period","dot"},{"page_up","pageup"},{"page_down","pagedown"},{"equal","equal"},{"minus","minus"},{"grave","grave"},
    {"bracketleft","leftbrace"},{"bracketright","rightbrace"},{"apostrophe","apostrophe"},
    {"kp_decimal","kpdot"},{"kp_enter","kpenter"},{"kp_add","kpplus"},{"kp_subtract","kpminus"},
    {"kp_multiply","kpasterisk"},{"kp_divide","kpslash"},{"print","sysrq"},
    {"caps_lock","capslock"},{"num_lock","numlock"},{"scroll_lock","scrolllock"},
    {"prior","pageup"},{"next","pagedown"},
    {"kp_home","kp7"},{"kp_up","kp8"},{"kp_prior","kp9"},{"kp_page_up","kp9"},
    {"kp_left","kp4"},{"kp_begin","kp5"},{"kp_right","kp6"},
    {"kp_end","kp1"},{"kp_down","kp2"},{"kp_next","kp3"},{"kp_page_down","kp3"},
    {"kp_insert","kp0"},{"kp_delete","kpdot"}
  };
  if(auto it=aliases.find(s);it!=aliases.end())s=it->second;
  if(s.size()==4&&s.starts_with("kp_")&&std::isdigit(static_cast<unsigned char>(s[3])))s.erase(2,1);
  if(!s.starts_with("key_"))s="key_"+s;
  std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return char(std::toupper(c));});
  int code=libevdev_event_code_from_name(EV_KEY,s.c_str());
  if(code<=KEY_RESERVED||code>KEY_MAX)return {};
  return EventCode{EV_KEY,unsigned(code)};
}
struct EventEdge {EventCode code;bool down;Time time;bool seed=false;};
inline void decode_event(const input_event& e,const std::vector<EventCode>& wanted,Time now,std::vector<EventEdge>& out){
  if(e.type==EV_KEY&&(e.value==0||e.value==1)){
    EventCode code{EV_KEY,e.code};
    if(std::find(wanted.begin(),wanted.end(),code)!=wanted.end())out.push_back({code,e.value!=0,now});
  }else if(e.type==EV_REL&&(e.code==REL_WHEEL||e.code==REL_HWHEEL)&&e.value){
    EventCode code{EV_REL,e.code,e.value>0?1:-1};
    if(std::find(wanted.begin(),wanted.end(),code)==wanted.end())return;
    // A malformed or extreme wheel delta must not grow the event queue.
    int count=std::min<int64_t>(32,e.value>0?int64_t(e.value):-int64_t(e.value));
    for(int i=0;i<count;++i){out.push_back({code,true,now});out.push_back({code,false,now});}
  }
}
// Separate the bounded read/sync policy from the descriptor owner so
// loss recovery can be tested without injecting desktop input.
template<class Next,class Supports,class Down,class Disconnect>
std::vector<EventEdge> collect_event_edges(bool& syncing,Time& time_floor,const std::vector<EventCode>& wanted,
    Time now,Next next,Supports supports,Down down,Disconnect disconnect,RelativeMotion* motion=nullptr){
  std::vector<EventEdge> out;
  for(int i=0;i<1024;++i){
    input_event e{};
    auto r=next(syncing?LIBEVDEV_READ_FLAG_SYNC:LIBEVDEV_READ_FLAG_NORMAL,e);
    if(r==LIBEVDEV_READ_STATUS_SYNC){if(!syncing&&motion)motion->gap();syncing=true;continue;}
    if(r==-EINTR)continue;
    if(r==-EAGAIN){
      if(syncing){
        syncing=false;if(motion)motion->resume();time_floor=std::max(time_floor,now);
        for(auto c:wanted)if(c.type==EV_KEY&&supports(c))out.push_back({c,down(c),time_floor,true});
        continue;
      }
      break;
    }
    if(r<0){disconnect();break;}
    if(syncing)continue;
    auto timestamp=int64_t(e.time.tv_sec)*1000+e.time.tv_usec/1000;
    // Never reorder post-sync buffered events before the recovery seed.
    // Keep the floor across batches, including after a bounded read.
    auto previous_size=out.size();
    auto event_time=std::max(time_floor,std::min(now,timestamp));
    if(motion)motion->observe(e,event_time);
    decode_event(e,wanted,event_time,out);
    if(out.size()!=previous_size)time_floor=event_time;
  }
  return out;
}
class EventInput {
  int fd=-1;
  libevdev* dev=nullptr;
  bool syncing=false;
  Time time_floor=0;
  RelativeMotion motion;
  bool exhausted=false;
public:
  EventInput()=default;
  EventInput(const EventInput&)=delete;
  EventInput& operator=(const EventInput&)=delete;
  ~EventInput(){close();}
  void close(){if(dev)libevdev_free(dev);dev=nullptr;if(fd>=0)::close(fd);fd=-1;syncing=false;time_floor=0;motion={};exhausted=false;}
  bool ready()const{return dev!=nullptr;}
  int descriptor()const{return fd;}
  bool buffered()const{return ready()&&(syncing||exhausted||libevdev_has_event_pending(dev)>0);}
  bool open(const InputIdentity& identity){
    close();
    fd=::open(identity.node.c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    if(!identity.matches(fd)||libevdev_new_from_fd(fd,&dev)<0||
       libevdev_set_clock_id(dev,CLOCK_MONOTONIC)<0){close();return false;}
    return true;
  }
  bool supports(EventCode c)const{return ready()&&libevdev_has_event_code(dev,c.type,c.code);}
  bool down(EventCode c)const{return c.type==EV_KEY&&supports(c)&&libevdev_get_event_value(dev,c.type,c.code)==1;}
  void configure_relative(std::vector<int> codes){
    std::erase_if(codes,[&](int code){return !relative_code(code)||!supports({EV_REL,unsigned(code)});});
    motion.configure(codes);
  }
  RelativeSample relative(int code)const{return motion.sample(code);}
  std::vector<EventEdge> collect(const std::vector<EventCode>& wanted,Time now){
    if(!ready())return {};
    int reads=0;
    auto edges=collect_event_edges(syncing,time_floor,wanted,now,
      [this,&reads](unsigned flag,input_event& e){++reads;return libevdev_next_event(dev,flag,&e);},
      [this](EventCode c){return supports(c);},[this](EventCode c){return down(c);},
      [this]{close();},&motion);
    exhausted=ready()&&reads>=1024;return edges;
  }
};
}
