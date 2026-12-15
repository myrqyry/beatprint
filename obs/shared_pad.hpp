#pragma once
#include "gamepad_input.hpp"
#include "device_identity.hpp"
#include <array>
namespace jkps {
struct PadSample {js_event raw;Time time;};
struct PadSamples {std::vector<PadSample> events;bool disconnected=false;};
// Only current device values are retained, never a historical raw stream.
// Each subscriber interprets the same samples with its own hysteresis.
class PadStream {
  std::array<std::optional<int16_t>,256> button_state{},axis_state{};
  InputClock clock;
public:
  void reset(){button_state={};axis_state={};clock.reset();}
  PadSamples read_events(int fd,Time now){
    PadSamples out;std::vector<js_event> raw;
    for(int i=0;i<1024;++i){
      js_event e{};auto n=read(fd,&e,sizeof e);
      if(n==sizeof e){raw.push_back(e);continue;}
      if(n<0&&errno==EINTR)continue;
      if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;
      out.disconnected=true;break;
    }
    if(!raw.empty()&&!clock.ready())clock.calibrate(raw.back().time,now);
    for(auto e:raw){
      const auto type=e.type&~JS_EVENT_INIT;
      if(type==JS_EVENT_BUTTON)button_state[e.number]=e.value;
      else if(type==JS_EVENT_AXIS)axis_state[e.number]=e.value;
      else continue;
      out.events.push_back({e,clock.map(e.time,now)});
    }
    return out;
  }
  static void dispatch(PadDecoder& decoder,const PadSample& sample,std::vector<InputEvent>& events){
    std::vector<PadRawEdge> raw;decoder.consume(sample.raw,raw);
    for(auto& e:raw)events.push_back({e.lane,e.down,sample.time,e.seed});
  }
  void seed(PadDecoder& decoder,Time now,std::vector<InputEvent>& events)const{
    for(unsigned i=0;i<256;++i){
      if(button_state[i])dispatch(decoder,{{0,*button_state[i],JS_EVENT_BUTTON|JS_EVENT_INIT,uint8_t(i)},now},events);
      if(axis_state[i])dispatch(decoder,{{0,*axis_state[i],JS_EVENT_AXIS|JS_EVENT_INIT,uint8_t(i)},now},events);
    }
  }
};
class SharedPadDevice {
  int fd=-1;
  unsigned char buttons=0,axes=0;
public:
  PadStream stream;
  SharedPadDevice()=default;
  SharedPadDevice(const SharedPadDevice&)=delete;
  ~SharedPadDevice(){close();}
  bool ready()const{return fd>=0;}
  int descriptor()const{return fd;}
  void close(){if(fd>=0)::close(fd);fd=-1;buttons=axes=0;stream.reset();}
  bool open(const InputIdentity& identity){
    close();
    fd=::open(identity.node.c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    if(!identity.matches(fd)){close();return false;}
    if(ioctl(fd,JSIOCGBUTTONS,&buttons)<0||ioctl(fd,JSIOCGAXES,&axes)<0){close();return false;}
    return true;
  }
  PadDecoder decoder(const std::vector<Binding>& bindings,int threshold)const{return PadDecoder(bindings,buttons,axes,threshold);}
};
}
