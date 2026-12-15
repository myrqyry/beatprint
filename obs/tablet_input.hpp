#pragma once
#include "device_identity.hpp"
#include <libevdev/libevdev.h>
#include <linux/input.h>
#include <fcntl.h>
#include <unistd.h>
#include <algorithm>
#include <string>
#include <cerrno>
namespace jkps {
struct AxisRange {
  int min,max;
  double norm(int v)const{return max>min?std::clamp((double(v)-min)/(double(max)-min),0.,1.):0.;}
};
struct TabletState {
  double x=0,y=0,pressure=0;
  bool present=false,touch=false;
  bool operator==(const TabletState&)const=default;
};
class TabletDecoder {
  AxisRange x,y,p;
  TabletState pending,committed;
  bool pen=false,eraser=false;
public:
  TabletDecoder(AxisRange x={0,1},AxisRange y={0,1},AxisRange p={0,1}):x(x),y(y),p(p){}
  void consume(unsigned type,unsigned code,int value){
    if(type==EV_ABS){
      if(code==ABS_X)pending.x=x.norm(value);
      else if(code==ABS_Y)pending.y=y.norm(value);
      else if(code==ABS_PRESSURE)pending.pressure=p.norm(value);
    }else if(type==EV_KEY){
      if(code==BTN_TOOL_PEN)pen=value!=0;
      else if(code==BTN_TOOL_RUBBER)eraser=value!=0;
      else if(code==BTN_TOUCH)pending.touch=value!=0;
    }else if(type==EV_SYN && code==SYN_REPORT){
      pending.present=pen||eraser||pending.touch;
      committed=pending;
      if(!committed.present){committed.touch=false;committed.pressure=0;}
    }
  }
  TabletState state()const{return committed;}
};
// A bounded drain must yield to the other capture devices, but must
// not sleep on poll() when libevdev still has buffered or sync work.
enum class TabletDrain {Drained,Exhausted,Disconnected};
inline bool tablet_needs_poll(bool ready,bool syncing,bool pending,TabletDrain drain){
  return ready&&(syncing||pending||drain==TabletDrain::Exhausted);
}
template<class Next,class Seed>
TabletDrain collect_tablet_events(TabletDecoder& decoder,bool& syncing,Next next,Seed seed){
  for(int i=0;i<2048;++i){
    input_event event{};
    const int r=next(syncing?LIBEVDEV_READ_FLAG_SYNC:LIBEVDEV_READ_FLAG_NORMAL,event);
    if(r==LIBEVDEV_READ_STATUS_SYNC){syncing=true;continue;}
    if(r==-EINTR)continue;
    if(r==-EAGAIN){
      if(syncing){syncing=false;seed();continue;}
      return TabletDrain::Drained;
    }
    if(r<0)return TabletDrain::Disconnected;
    if(!syncing)decoder.consume(event.type,event.code,event.value);
  }
  return TabletDrain::Exhausted;
}
class TabletInput {
  int fd=-1;
  libevdev* dev=nullptr;
  TabletDecoder decoder;
  bool syncing=false;
  TabletDrain drain=TabletDrain::Drained;
  void seed(){
    for(auto code:{ABS_X,ABS_Y,ABS_PRESSURE})
      decoder.consume(EV_ABS,code,libevdev_get_event_value(dev,EV_ABS,code));
    for(auto code:{BTN_TOOL_PEN,BTN_TOOL_RUBBER,BTN_TOUCH})
      decoder.consume(EV_KEY,code,libevdev_get_event_value(dev,EV_KEY,code));
    decoder.consume(EV_SYN,SYN_REPORT,0);
  }
public:
  TabletInput()=default;
  TabletInput(const TabletInput&)=delete;
  TabletInput& operator=(const TabletInput&)=delete;
  ~TabletInput(){close();}
  void close(){if(dev)libevdev_free(dev);dev=nullptr;if(fd>=0)::close(fd);fd=-1;decoder=TabletDecoder{};syncing=false;drain=TabletDrain::Drained;}
  bool ready()const{return dev!=nullptr;}
  int descriptor()const{return fd;}
  bool buffered()const{return ready()&&tablet_needs_poll(true,syncing,libevdev_has_event_pending(dev)>0,drain);}
  bool open(const std::string& path){
    close();
    auto identity=resolve_input("/dev/input",input_relative(path,InputKind::Tablet),InputKind::Tablet);
    return identity&&open(*identity);
  }
  bool open(const InputIdentity& identity){
    close();
    fd=::open(identity.node.c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    if(!identity.matches(fd)){close();return false;}
    if(libevdev_new_from_fd(fd,&dev)<0){close();return false;}
    auto* x=libevdev_get_abs_info(dev,ABS_X);auto* y=libevdev_get_abs_info(dev,ABS_Y);auto* p=libevdev_get_abs_info(dev,ABS_PRESSURE);
    if(!x||!y||!p||x->maximum<=x->minimum||y->maximum<=y->minimum||p->maximum<=p->minimum||
       !libevdev_has_event_code(dev,EV_KEY,BTN_TOOL_PEN)){close();return false;}
    decoder=TabletDecoder({x->minimum,x->maximum},{y->minimum,y->maximum},{p->minimum,p->maximum});seed();return true;
  }
  TabletState state()const{return decoder.state();}
  bool collect(){
    if(!ready())return false;
    auto before=state();
    drain=collect_tablet_events(decoder,syncing,
      [this](unsigned flag,input_event& event){return libevdev_next_event(dev,flag,&event);},
      [this]{seed();});
    if(drain==TabletDrain::Disconnected){close();return true;}
    return before!=state();
  }
};
}
