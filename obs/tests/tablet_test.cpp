#include "tablet_input.hpp"
#include <iostream>
#include <vector>
#include <utility>
#include <stdexcept>
using namespace jkps;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){
  TabletDecoder d({0,1000},{100,1100},{0,2047});
  d.consume(EV_ABS,ABS_X,250);d.consume(EV_ABS,ABS_Y,600);d.consume(EV_ABS,ABS_PRESSURE,1024);
  d.consume(EV_KEY,BTN_TOOL_PEN,1);d.consume(EV_KEY,BTN_TOUCH,1);
  check(!d.state().present,"report not published before sync");
  d.consume(EV_SYN,SYN_REPORT,0);
  auto s=d.state();check(s.present && s.touch && s.x==.25 && s.y==.5 && s.pressure>.49 && s.pressure<.51,"normalized atomic tablet sample");
  d.consume(EV_KEY,BTN_TOOL_PEN,0);d.consume(EV_KEY,BTN_TOUCH,0);d.consume(EV_SYN,SYN_REPORT,0);
  check(!d.state().present && !d.state().touch && d.state().pressure==0,"leave proximity clears pressure");
  d.consume(EV_ABS,ABS_X,99999);d.consume(EV_KEY,BTN_TOOL_PEN,1);d.consume(EV_SYN,SYN_REPORT,0);
  check(d.state().x==1,"clamp out-of-range coordinate");
  // Simulate libevdev status codes without injecting host input.
  using Event=std::pair<int,input_event>;
  auto event=[](int status,unsigned type=0,unsigned code=0,int value=0){
    input_event e{};e.type=type;e.code=code;e.value=value;return Event{status,e};
  };
  TabletDecoder stream({0,1000},{0,1000},{0,1000});
  bool syncing=false;int seeds=0;
  auto run=[&](std::vector<Event> sequence){
    size_t index=0;
    return collect_tablet_events(stream,syncing,[&](unsigned flag,input_event& e){
      check(flag==(syncing?LIBEVDEV_READ_FLAG_SYNC:LIBEVDEV_READ_FLAG_NORMAL),"correct read mode");
      if(index==sequence.size())return -EAGAIN;
      auto [r,raw]=sequence[index++];e=raw;return r;
    },[&]{
      ++seeds;stream.consume(EV_ABS,ABS_X,700);stream.consume(EV_ABS,ABS_Y,800);
      stream.consume(EV_ABS,ABS_PRESSURE,500);stream.consume(EV_KEY,BTN_TOOL_PEN,1);
      stream.consume(EV_KEY,BTN_TOUCH,1);stream.consume(EV_SYN,SYN_REPORT,0);
    });
  };
  auto result=run({event(-EINTR),event(0,EV_ABS,ABS_X,200),event(0,EV_KEY,BTN_TOOL_PEN,1),event(0,EV_SYN,SYN_REPORT)});
  check(result==TabletDrain::Drained&&stream.state().present&&stream.state().x==.2,"interrupted read preserves device and report");
  std::vector<Event> burst(2047,event(0,EV_ABS,ABS_X,300));
  burst.push_back(event(0,EV_ABS,ABS_Y,400));
  check(run(burst)==TabletDrain::Exhausted&&stream.state().x==.2,"budget exhaustion preserves partial report");
  check(tablet_needs_poll(true,false,false,TabletDrain::Exhausted),"budget exhaustion requests immediate poll");
  check(run({event(0,EV_SYN,SYN_REPORT)})==TabletDrain::Drained&&stream.state().x==.3&&stream.state().y==.4,"next batch completes atomic report");
  burst.assign(2048,event(LIBEVDEV_READ_STATUS_SYNC,EV_ABS,ABS_X,999));
  check(run(burst)==TabletDrain::Exhausted&&syncing&&seeds==0&&stream.state().x==.3,"sync loss spanning budget retains previous state");
  check(tablet_needs_poll(true,true,false,TabletDrain::Drained),"sync completion must not wait for fd readability");
  check(run({event(-EINTR),event(LIBEVDEV_READ_STATUS_SYNC,EV_ABS,ABS_X,999),event(-EAGAIN),
    event(0,EV_ABS,ABS_X,900),event(0,EV_SYN,SYN_REPORT)})==TabletDrain::Drained&&
    !syncing&&seeds==1&&stream.state().x==.9&&stream.state().y==.8&&stream.state().touch,"reseed once then consume fresh report");
  check(run({event(-ENODEV)})==TabletDrain::Disconnected,"fatal read reports disconnect");
  check(tablet_needs_poll(true,false,true,TabletDrain::Drained),"libevdev queued data requests immediate poll");
  check(!tablet_needs_poll(true,false,false,TabletDrain::Drained)&&!tablet_needs_poll(false,true,true,TabletDrain::Exhausted),"idle or disconnected device does not spin");
  TabletInput device;check(!device.open("/dev/null")&&!device.buffered(),"reject non-tablet");
  std::cout<<"tablet report normalization, proximity and device rejection PASS\n";
}
