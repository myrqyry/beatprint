#pragma once
#include "overlay_model.hpp"
#include "input_clock.hpp"
#include "pointer_sample.hpp"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/XKBlib.h>
#include <X11/extensions/XInput2.h>
#include <cstdlib>
namespace jkps {
// A separate, shared core-X11 connection for explicit position capture.
// No raw event subscription, key queries, cursor warps, or history.
class X11MousePointer {
  Display* display=nullptr;
  CompanionPointer latest;
public:
  X11MousePointer()=default;
  X11MousePointer(const X11MousePointer&)=delete;
  ~X11MousePointer(){if(display)XCloseDisplay(display);}
  void suspend(){latest={};}
  bool ready()const{return display!=nullptr;}
  bool open(){if(!display)display=XOpenDisplay(nullptr);return ready();}
  CompanionPointer sample(Time now){
    if(!display)return {};
    Window root,child;int x=0,y=0,wx,wy;unsigned mask=0;
    const auto window=DefaultRootWindow(display);
    XWindowAttributes attrs{};
    const bool valid=XQueryPointer(display,window,&root,&child,&x,&y,&wx,&wy,&mask)&&
      XGetWindowAttributes(display,window,&attrs);
    latest=mouse_sample(latest,valid,x,y,attrs.width,attrs.height,
      (mask&(Button1Mask|Button2Mask|Button3Mask))!=0,now);
    return latest;
  }
};
struct X11Code { bool mouse; unsigned int value; bool operator==(const X11Code&)const=default; };
inline X11Code resolve_x11_binding(Display* display,const std::string& input){
      auto name=lower(input);
      if(is_pad_name(name))return {false,0};
      if(name.rfind("mouse",0)==0 || name.rfind("xbutton",0)==0 || name.rfind("wheel",0)==0){
        bool conventional=name.rfind("mouse",0)==0;
        auto n=name.substr(std::min(name.size(),conventional?size_t{5}:size_t{7}));
        char* end=nullptr;long button=std::strtol(n.c_str(),&end,10);
        bool valid=!n.empty() && *end=='\0' && button>=1 && button<=32;
        // Conventional mouse button names: left, right, middle, back, forward.
        if(conventional){
          if(button==2) button=3;else if(button==3) button=2;
          else if(button==4) button=8;else if(button==5) button=9;
        }
        if(name=="wheelup"){button=4;valid=true;}
        else if(name=="wheeldown"){button=5;valid=true;}
        else if(name=="wheelleft"){button=6;valid=true;}
        else if(name=="wheelright"){button=7;valid=true;}
        return {true,valid?static_cast<unsigned>(button):0};
      }else{
        std::string alias;
        if(name=="enter")alias="Return";
        else if(name=="esc")alias="Escape";
        else if(name=="shift")alias="Shift_L";
        else if(name=="ctrl" || name=="control")alias="Control_L";
        else if(name=="alt")alias="Alt_L";
        else if(name=="backspace")alias="BackSpace";
        else if(name=="capslock")alias="Caps_Lock";
        else if(name=="tab")alias="Tab";
        else if(name=="left")alias="Left";else if(name=="right")alias="Right";
        else if(name=="up")alias="Up";else if(name=="down")alias="Down";
        KeySym sym=XStringToKeysym(alias.empty()?input.c_str():alias.c_str());
        if(sym==NoSymbol) sym=XStringToKeysym(name.c_str());
        return {false,sym==NoSymbol||!display?0u:static_cast<unsigned>(XKeysymToKeycode(display,sym))};
      }
    }
class X11Input {
  Display* display=nullptr;
  int opcode=0;
  std::vector<X11Code> codes;
  InputClock clock;
  bool physical=false,subscribed=false;
  bool calibrate(){
    // Obtain server time on an unmapped private window. PropertyNotify
    // carries the server timestamp, independent of raw-event arrival.
    Window window=XCreateSimpleWindow(display,DefaultRootWindow(display),0,0,1,1,0,0,0);
    XSelectInput(display,window,PropertyChangeMask);
    const auto property=XInternAtom(display,"_JKPS_INPUT_CLOCK",False);
    const unsigned char value=1;
    const auto before=input_clock_ms();
    XChangeProperty(display,window,property,XA_INTEGER,8,PropModeReplace,&value,1);
    XSync(display,False);
    const auto after=input_clock_ms();
    XEvent event{};
    const bool got=XCheckTypedWindowEvent(display,window,PropertyNotify,&event);
    XDestroyWindow(display,window);
    if(got)clock.calibrate(static_cast<uint32_t>(event.xproperty.time),before+(after-before)/2);
    return got;
  }
public:
  ~X11Input(){close();}
  X11Input()=default;
  X11Input(const X11Input&)=delete;
  X11Input& operator=(const X11Input&)=delete;
  void close(){
    if(display){
      if(subscribed)suspend();
      XCloseDisplay(display);
    }
    display=nullptr;subscribed=false;codes.clear();clock.reset();
  }
  // Stop server-side event delivery and discard the private connection's
  // queued events. Keep the transport dormant until module teardown:
  // concurrent XCloseDisplay extension cleanup is unsafe in libXext.
  bool suspend(){
    if(!display||!subscribed)return true;
    unsigned char mask[XIMaskLen(XI_LASTEVENT)]={};
    XIEventMask selection{XIAllMasterDevices,static_cast<int>(sizeof mask),mask};
    if(XISelectEvents(display,DefaultRootWindow(display),&selection,1)!=Success)return false;
    // A server round trip makes the old event selection quiescent.
    // XSync(discard=True) leaks XI GenericEvent cookies on some libXi
    // builds; explicitly retrieve/free each queued cookie instead.
    XSync(display,False);
    while(XPending(display)){
      XEvent e;XNextEvent(display,&e);
      if(e.type==GenericEvent&&XGetEventData(display,&e.xcookie))XFreeEventData(display,&e.xcookie);
    }
    subscribed=false;codes.clear();clock.reset();return true;
  }
  static constexpr size_t physical_count=288;
  static size_t physical_index(X11Code c){return c.mouse?256+c.value-1:c.value;}
  X11Code resolve(const std::string& name)const{return resolve_x11_binding(display,name);}
  bool open(const std::vector<Binding>& bindings,Model& model,Time now=-1){
    return open_impl(bindings,model,now,false);
  }
  bool open_physical(Model& model,Time now){
    return open_impl({},model,now,true);
  }
private:
  bool open_impl(const std::vector<Binding>& bindings,Model& model,Time now,bool raw) {
    if(!raw||!physical||subscribed)close();
    physical=raw;
    if(!display){
      display=XOpenDisplay(nullptr);
      if(!display)return false;
      int event,error,major=2,minor=1;
      if(!XQueryExtension(display,"XInputExtension",&opcode,&event,&error) ||
         XIQueryVersion(display,&major,&minor)!=Success || (major==2 && minor<1)){close();return false;}
    }
    codes.clear();
    if(!calibrate()){close();return false;}
    if(physical){
      for(unsigned i=0;i<256;++i)codes.push_back({false,i>=8?i:0});
      for(unsigned i=1;i<=32;++i)codes.push_back({true,i});
    }else for(auto& b:bindings)codes.push_back(resolve_x11_binding(display,b.name));
    // Different aliases can resolve to the same physical input. Only count it once.
    for(size_t i=0;!physical&&i<codes.size();++i)
      for(size_t j=0;j<i;++j)
        if(codes[i].mouse==codes[j].mouse && codes[i].value==codes[j].value){codes[i].value=0;break;}
    unsigned char mask[XIMaskLen(XI_LASTEVENT)]={};
    XISetMask(mask,XI_RawKeyPress);XISetMask(mask,XI_RawKeyRelease);
    XISetMask(mask,XI_RawButtonPress);XISetMask(mask,XI_RawButtonRelease);
    XIEventMask selection{XIAllMasterDevices,static_cast<int>(sizeof mask),mask};
    if(XISelectEvents(display,DefaultRootWindow(display),&selection,1)!=Success){close();return false;}
    subscribed=true;
    XSync(display,False);
    char keys[32]={}; XQueryKeymap(display,keys);
    Window root,child;int rx,ry,wx,wy;unsigned state=0;
    XQueryPointer(display,DefaultRootWindow(display),&root,&child,&rx,&ry,&wx,&wy,&state);
    // XIQueryPointer includes side buttons that the core pointer mask omits.
    bool mouse_down[33]={};
    for(unsigned b=1;b<=5;++b)mouse_down[b]=(state & (Button1Mask<<(b-1)))!=0;
    int device_count=0;
    auto* devices=XIQueryDevice(display,XIAllMasterDevices,&device_count);
    for(int n=0;devices&&n<device_count;++n){
      if(devices[n].use!=XIMasterPointer)continue;
      Window pointer_root,pointer_child;double root_x,root_y,win_x,win_y;
      XIButtonState buttons{};XIModifierState mods{};XIGroupState group{};
      if(XIQueryPointer(display,devices[n].deviceid,DefaultRootWindow(display),&pointer_root,&pointer_child,
                        &root_x,&root_y,&win_x,&win_y,&buttons,&mods,&group)){
        for(unsigned b=1;b<=32;++b)
          if(buttons.mask&&b/8<unsigned(buttons.mask_len)&&XIMaskIsSet(buttons.mask,b))mouse_down[b]=true;
      }
      if(buttons.mask)XFree(buttons.mask);
    }
    if(devices)XIFreeDeviceInfo(devices);
    for(size_t i=0;i<codes.size();++i){
      const auto c=codes[i];
      if(!physical&&is_pad_name(bindings[i].name))continue;
      bool down=c.mouse?(c.value>=1 && c.value<=32 && mouse_down[c.value]):
        (c.value>0 && (static_cast<unsigned char>(keys[c.value/8]) & (1u<<(c.value%8))));
      model.seed(i,down,now);
    }
    return true;
  }
public:
  bool ready()const{return display&&subscribed;}
  int descriptor()const{return ready()?ConnectionNumber(display):-1;}
  bool buffered()const{return ready()&&XEventsQueued(display,QueuedAlready)>0;}
  size_t valid_count()const{return std::count_if(codes.begin(),codes.end(),[](auto c){return c.value!=0;});}
  std::vector<InputEvent> collect(Time now) {
    if(!ready())return {};
    struct Edge {size_t index;bool down;uint32_t time;};
    std::vector<Edge> edges; uint32_t latest=0;
    // Bound processing per video tick; ignore all unconfigured keys.
    for(unsigned n=0;n<4096 && XPending(display);++n){
      XEvent e;XNextEvent(display,&e);
      if(e.type!=GenericEvent || e.xcookie.extension!=opcode || !XGetEventData(display,&e.xcookie))continue;
      const int type=e.xcookie.evtype;
      if(type==XI_RawKeyPress || type==XI_RawKeyRelease || type==XI_RawButtonPress || type==XI_RawButtonRelease){
        auto* raw=static_cast<XIRawEvent*>(e.xcookie.data);
        bool mouse=type==XI_RawButtonPress||type==XI_RawButtonRelease;
        bool down=type==XI_RawKeyPress||type==XI_RawButtonPress;
        latest=static_cast<uint32_t>(raw->time);
        if(mouse || !(raw->flags & XIKeyRepeat)){
          if(physical){
            unsigned detail=static_cast<unsigned>(raw->detail);
            if(mouse?(detail>=1&&detail<=32):(detail>=8&&detail<=255))
              edges.push_back({physical_index({mouse,detail}),down,latest});
          }else for(size_t i=0;i<codes.size();++i)
            if(codes[i].value && codes[i].mouse==mouse && codes[i].value==static_cast<unsigned>(raw->detail))
              edges.push_back({i,down,latest});
        }
      }
      XFreeEventData(display,&e.xcookie);
    }
    std::vector<InputEvent> result;result.reserve(edges.size());
    for(auto& e:edges)result.push_back({e.index,e.down,clock.map(e.time,now),false});
    return result;
  }
  bool drain(Model& model,Time now) {
    auto events=collect(now);apply_events(model,events);return !events.empty();
  }
};
}
