#include "x11_input.hpp"
#include <X11/extensions/XTest.h>
#include <iostream>
#include <chrono>
#include <thread>
#include <stdexcept>
using jkps::Model;
jkps::Time now_ms(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
void check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
int main(){
  Display* d=XOpenDisplay(nullptr);
  check(d!=nullptr,"X11 test display required");
  auto enter_code=jkps::resolve_x11_binding(d,"Enter");
  check(enter_code.value>0&&enter_code==jkps::resolve_x11_binding(d,"Return"),"diagnostics use physical keyboard aliases");
  check(jkps::resolve_x11_binding(d,"Mouse2")==jkps::resolve_x11_binding(d,"XButton3"),"diagnostics use physical mouse aliases");
  check(!jkps::resolve_x11_binding(d,"not_a_key").value,"invalid name detected without subscribing");
  jkps::X11Input input;Model model(2);
  check(input.open(jkps::parse_bindings("z,Mouse1"),model),"XI2.1 backend open");
  check(input.valid_count()==2,"binding resolution");
  auto z=XKeysymToKeycode(d,XStringToKeysym("z"));
  auto x=XKeysymToKeycode(d,XStringToKeysym("x"));
  XTestFakeKeyEvent(d,x,True,0);XTestFakeKeyEvent(d,x,False,0);
  for(int i=0;i<4;++i){XTestFakeKeyEvent(d,z,True,0);XTestFakeKeyEvent(d,z,False,0);}
  XTestFakeButtonEvent(d,1,True,0);XTestFakeButtonEvent(d,1,False,0);
  XSync(d,False);
  check(input.drain(model,now_ms()),"raw events delivered");
  check(model.total==5 && model.keys[0].count==4 && model.keys[1].count==1,"all fast taps and only configured input");
  check(!model.keys[0].down && !model.keys[1].down,"releases observed");
  input.close();
  XTestFakeKeyEvent(d,z,True,0);XSync(d,False);
  check(input.open(jkps::parse_bindings("z,Mouse1"),model),"reopen");
  check(model.keys[0].down && model.total==5,"held key seeded without phantom count");
  XTestFakeKeyEvent(d,z,False,0);XSync(d,False);input.drain(model,now_ms());
  check(!model.keys[0].down,"release after reconnect");
  input.close();
  Model aliases(5);
  check(input.open(jkps::parse_bindings("Enter,Return,Mouse4,WheelUp,wheel"),aliases),"invalid and alias bindings do not throw");
  check(input.valid_count()==3,"reject duplicate physical key and invalid wheel name");
  auto enter=XKeysymToKeycode(d,XStringToKeysym("Return"));
  XTestFakeKeyEvent(d,enter,True,0);XTestFakeKeyEvent(d,enter,False,0);
  XTestFakeButtonEvent(d,8,True,0);XTestFakeButtonEvent(d,8,False,0);
  XTestFakeButtonEvent(d,4,True,0);XTestFakeButtonEvent(d,4,False,0);
  XSync(d,False);input.drain(aliases,now_ms());
  check(aliases.total==3 && aliases.keys[0].count==1 && aliases.keys[2].count==1 && aliases.keys[3].count==1,"side buttons, scroll, and alias deduplication");
  input.close();
  Model mixed(2);mixed.seed(1,true);
  check(input.open(jkps::parse_bindings("z,Pad0"),mixed),"mixed X11/controller setup");
  check(input.valid_count()==1 && mixed.keys[1].down,"X11 initialization leaves controller state intact");
  XTestFakeKeyEvent(d,z,True,0);XTestFakeKeyEvent(d,z,False,0);XSync(d,False);
  auto events=input.collect(now_ms());events.push_back({1,false,1030,false});
  apply_events(mixed,events);
  check(mixed.total==1 && !mixed.keys[0].down && !mixed.keys[1].down,"mixed backend chronological dispatch");
  input.close();
  Model timing(1);
  check(input.open(jkps::parse_bindings("z"),timing,now_ms()),"timing backend");
  XTestFakeKeyEvent(d,z,True,0);XSync(d,False);
  std::this_thread::sleep_for(std::chrono::milliseconds(45));
  auto first=input.collect(now_ms());check(first.size()==1,"separate press");
  const auto press_observed=now_ms();
  XTestFakeKeyEvent(d,z,False,0);XSync(d,False);
  std::this_thread::sleep_for(std::chrono::milliseconds(110));
  auto second=input.collect(now_ms());check(second.size()==1,"separate release");
  check(first[0].time<=press_observed-25&&second[0].time<=now_ms()-80,"server timestamps independent of observation delay");
  check(second[0].time-first[0].time>=25&&second[0].time-first[0].time<100,"actual hold not frame interval");
  input.close();
  XTestFakeButtonEvent(d,8,True,0);XSync(d,False);
  Model side(1);check(input.open(jkps::parse_bindings("Mouse4"),side,now_ms()),"side button seed");
  check(side.keys[0].down&&side.total==0,"held side button seeded without count");
  XTestFakeButtonEvent(d,8,False,0);XSync(d,False);input.drain(side,now_ms());
  check(!side.keys[0].down,"side button release observed");
  input.close();XCloseDisplay(d);
  std::cout<<"XInput2 real event integration PASS\n";
}
