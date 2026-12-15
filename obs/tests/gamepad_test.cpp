#include "gamepad_input.hpp"
#include "shared_pad.hpp"
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
void send(int fd,uint32_t t,int16_t v,uint8_t type,uint8_t n){
  js_event e{t,v,type,n};check(write(fd,&e,sizeof e)==sizeof e,"write joystick event");
}
int main(int argc,char** argv){
  if(argc==2 && std::string(argv[1])=="--probe-device"){
    GamepadInput pad;
    auto bindings=parse_bindings("Pad0,PadAxis0+");
    check(pad.open(0,bindings,60),"real js0 device opened");
    check(pad.valid_count()==2,"real device capabilities");
    auto initial=pad.collect(1000);
    check(!initial.disconnected,"initial kernel events read");
    // Only validate connection and capabilities; do not print live control state.
    std::cout<<"Real js0 device open, capability negotiation and initial read PASS\n";
    return 0;
  }
  auto keys=parse_bindings("z:Z,Pad0:A,PadAxis0-:Left,PadAxis0+:Right,Pad00:Duplicate,Pad99:Invalid,PadAxis:Invalid");
  check(is_pad_name(keys[1].name) && !is_pad_name(keys[0].name),"partition bindings");
  PadDecoder decoder(keys,4,2,60);
  check(decoder.valid_count()==3,"capability and duplicate checks");
  check(!decoder.axis_samples()[2].valid(),"unseeded axis unavailable");
  check(normalize_pad_axis(-32768)==-1&&normalize_pad_axis(-32767)==-1&&normalize_pad_axis(0)==0&&normalize_pad_axis(32767)==1,"symmetric calibrated axis range");
  int fds[2];check(pipe2(fds,O_NONBLOCK|O_CLOEXEC)==0,"isolated input pipe");
  Model m(keys.size());
  send(fds[1],100,1,JS_EVENT_BUTTON|JS_EVENT_INIT,0);
  send(fds[1],101,-25000,JS_EVENT_AXIS|JS_EVENT_INIT,0);
  auto r=read_pad_events(fds[0],decoder,1000);
  apply_events(m,r.events);
  check(!r.disconnected && m.total==0 && m.keys[1].down && m.keys[2].down,"initial held state without invented press");
  auto initial_axes=decoder.axis_samples();
  check(initial_axes[2].axis==0&&initial_axes[2].direction==-1&&initial_axes[2].raw==-25000&&initial_axes[3].raw==-25000,"same observed raw value for both mapped directions");
  check(!initial_axes[0].valid()&&!initial_axes[1].valid()&&!initial_axes[5].valid(),"only valid configured axes exposed");
  send(fds[1],110,0,JS_EVENT_BUTTON,0);
  send(fds[1],111,1,JS_EVENT_BUTTON,0);
  send(fds[1],112,1,JS_EVENT_BUTTON,0);
  send(fds[1],113,-17000,JS_EVENT_AXIS,0);
  send(fds[1],114,-12000,JS_EVENT_AXIS,0);
  send(fds[1],115,23000,JS_EVENT_AXIS,0);
  send(fds[1],116,17000,JS_EVENT_AXIS,0);
  send(fds[1],117,12000,JS_EVENT_AXIS,0);
  send(fds[1],118,1,JS_EVENT_BUTTON,3);
  r=read_pad_events(fds[0],decoder,1018);apply_events(m,r.events);
  check(m.total==2 && m.keys[1].down && !m.keys[2].down && !m.keys[3].down,"rising edges, axis hysteresis and configured-only input");
  check(decoder.axis_samples()[3].raw==12000,"subthreshold sample survives digital release");
  // A kernel reinitialization can also report that a previously held input is now released.
  send(fds[1],119,0,JS_EVENT_BUTTON|JS_EVENT_INIT,0);
  r=read_pad_events(fds[0],decoder,1019);apply_events(m,r.events);
  check(!m.keys[1].down && m.keys[1].trails.back().end>=0,"resynchronization closes stale held trail");
  send(fds[1],120,1,JS_EVENT_BUTTON,0);
  r=read_pad_events(fds[0],decoder,1020);apply_events(m,r.events);
  check(m.keys[1].down && m.total==3,"new press after resynchronization");
  close(fds[1]);r=read_pad_events(fds[0],decoder,1020);apply_events(m,r.events);
  check(r.disconnected && !m.keys[1].down && m.total==3,"disconnect releases held state");
  check(!decoder.axis_samples()[2].valid()&&!decoder.axis_samples()[3].valid(),"disconnect clears observed analog values");
  m.advance(1020,100);
  check(m.hold_summary(1).completed.count==0,"initial, resynchronized and disconnected joystick holds are not complete samples");
  check(m.hold_summary(3).completed.count==1,"ordinary axis press and release retain complete hold");
  PadDecoder timing(parse_bindings("Pad0"),1,0,60);
  int timing_fds[2];check(pipe2(timing_fds,O_NONBLOCK|O_CLOEXEC)==0,"timing pipe");
  send(timing_fds[1],0xfffffff0u,0,JS_EVENT_BUTTON|JS_EVENT_INIT,0);
  read_pad_events(timing_fds[0],timing,2000);
  send(timing_fds[1],0xfffffffau,1,JS_EVENT_BUTTON,0);
  auto first=read_pad_events(timing_fds[0],timing,2030);
  send(timing_fds[1],4,0,JS_EVENT_BUTTON,0);
  auto second=read_pad_events(timing_fds[0],timing,2070);
  check(first.events.size()==1&&second.events.size()==1&&second.events[0].time-first.events[0].time==10,"separate drains preserve joystick intervals across wrap");
  close(timing_fds[0]);close(timing_fds[1]);
  // A single read stream, two independent axis thresholds and lane maps.
  int shared[2];check(pipe2(shared,O_NONBLOCK|O_CLOEXEC)==0,"shared joystick pipe");
  PadStream stream;
  PadDecoder soft(parse_bindings("PadAxis0+,Pad0"),1,1,40);
  PadDecoder firm(parse_bindings("Pad0,PadAxis0+"),1,1,80);
  Model low(2),high(2);
  auto dispatch=[&](Time now){
    auto samples=stream.read_events(shared[0],now);
    std::vector<InputEvent> a,b;
    for(auto& e:samples.events){PadStream::dispatch(soft,e,a);PadStream::dispatch(firm,e,b);}
    if(samples.disconnected){soft.disconnect(a,now);firm.disconnect(b,now);}
    apply_events(low,a);apply_events(high,b);
    return samples.disconnected;
  };
  send(shared[1],0xfffffff0u,0,JS_EVENT_AXIS|JS_EVENT_INIT,0);
  send(shared[1],0xfffffff0u,0,JS_EVENT_BUTTON|JS_EVENT_INIT,0);
  dispatch(5000);
  send(shared[1],0xfffffffau,18000,JS_EVENT_AXIS,0);dispatch(5030);
  check(low.keys[0].down&&!high.keys[1].down&&low.total==1&&high.total==0,"shared raw values, independent thresholds");
  check(soft.axis_samples()[0]==firm.axis_samples()[1]&&soft.axis_samples()[0].raw==18000,"different thresholds share same analog observation");
  send(shared[1],4,29000,JS_EVENT_AXIS,0);
  send(shared[1],5,1,JS_EVENT_BUTTON,0);dispatch(5070);
  check(low.total==2&&high.total==2&&high.keys[1].down,"both subscribers see physical transitions");
  check(high.keys[1].pressed_at-low.keys[0].pressed_at==10,"common device timestamp epoch across wrap");
  PadDecoder late(parse_bindings("Pad0,PadAxis0+"),1,1,60);
  std::vector<InputEvent> seeds;stream.seed(late,5080,seeds);
  Model join(2);apply_events(join,seeds);
  check(join.keys[0].down&&join.keys[1].down&&join.total==0,"late subscriber seeded from current device state");
  check(late.axis_samples()[1].raw==29000,"late subscriber seeds measured position without replay");
  send(shared[1],6,18000,JS_EVENT_AXIS,0);dispatch(5085);
  check(low.keys[0].down&&!high.keys[1].down,"independent release hysteresis");
  close(shared[1]);check(dispatch(5090),"shared stream disconnect");
  check(!low.keys[0].down&&!low.keys[1].down&&!high.keys[0].down,"disconnect releases each subscriber");
  close(shared[0]);
  close(fds[0]);
  std::cout<<"joystick event transport, decoding and disconnect PASS\n";
}
