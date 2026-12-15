#include "capture_worker.hpp"
#include "render_profile.hpp"
#include <memory>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <X11/extensions/XTest.h>
#include <libevdev/libevdev-uinput.h>
#include <linux/input.h>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace jkps;
using namespace std::chrono_literals;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F> void wait_until(F condition,const char* message){
  for(int i=0;i<200;++i){if(condition())return;std::this_thread::sleep_for(5ms);}
  check(false,message);
}
int main(int argc,char** argv){
  if(argc==2&&std::string(argv[1])=="--probe-relative"){
    // Explicit, opt-in integration test. No key or mouse event capability.
    std::unique_ptr<libevdev,decltype(&libevdev_free)> desc(libevdev_new(),libevdev_free);
    libevdev_set_name(desc.get(),"Rhythm Workshop isolated relative dial fixture");
    check(libevdev_enable_event_code(desc.get(),EV_REL,REL_DIAL,nullptr)==0,"virtual dial capability");
    libevdev_uinput* created=nullptr;
    check(libevdev_uinput_create_from_device(desc.get(),LIBEVDEV_UINPUT_OPEN_MANAGED,&created)==0,"create isolated dial (requires existing uinput permission)");
    std::unique_ptr<libevdev_uinput,decltype(&libevdev_uinput_destroy)> device(created,libevdev_uinput_destroy);
    const char* node=libevdev_uinput_get_devnode(device.get());check(node,"dial node");
    std::cout<<"Virtual dial node "<<node<<std::endl;
    // udev may apply ACLs after node creation. Check readiness before
    // creating subscribers so the worker's retry backoff is not involved.
    for(int i=0;i<100&&access(node,R_OK)!=0;++i)std::this_thread::sleep_for(50ms);
    if(access(node,R_OK)!=0){
      std::cout<<"Virtual dial read permission unavailable: "<<strerror(errno)<<std::endl;
      return 77;
    }
    CaptureConfig config;config.enabled=true;config.keyboard_backend=KeyboardBackend::Disabled;
    config.encoder_path=node;config.encoder_codes={REL_DIAL,-1};
    CaptureWorker a,b,unrequested,late;
    a.configure(config);b.configure(config);
    auto none=config;none.encoder_codes={-1,-1};unrequested.configure(none);
    wait_until([&]{return a.status().relative[0].valid&&b.status().relative[0].valid;},"shared dial ready");
    auto session=a.status().relative[0].session;
    check(session&&session==b.status().relative[0].session,"one shared event device session");
    auto emit=[&](int value){
      check(libevdev_uinput_write_event(device.get(),EV_REL,REL_DIAL,value)==0&&
        libevdev_uinput_write_event(device.get(),EV_SYN,SYN_REPORT,0)==0,"write isolated dial report");
    };
    emit(12);wait_until([&]{return a.status().relative[0].net==12&&b.status().relative[0].net==12;},"actual kernel report fanout");
    emit(-5);wait_until([&]{return a.status().relative[0].net==7&&b.status().relative[0].travel==17;},"reverse kernel report and travel");
    check(!unrequested.status().relative[0].valid&&a.take().events.empty()&&b.take().events.empty(),"no unrequested samples or fabricated edges");
    late.configure(config);wait_until([&]{return late.status().relative[0].net==7;},"late subscriber sees current shared session");
    a.configure({});check(!a.status().relative[0].valid,"retired reader clears state");
    emit(2);wait_until([&]{return b.status().relative[0].net==9&&late.status().relative[0].net==9;},"remaining readers continue");
    device.reset();wait_until([&]{return !b.status().relative[0].valid&&!late.status().relative[0].valid;},"kernel removal clears relative samples");
    a.shutdown();b.shutdown();late.shutdown();unrequested.shutdown();shutdown_capture_hub();
    std::cout<<"Real isolated uinput dial, shared evdev session, signed travel, retirement and disconnect PASS\n";
    return 0;
  }
  if(argc==2&&std::string(argv[1])=="--probe-shared-pad"){
    CaptureWorker a,b;
    CaptureConfig first;first.enabled=true;first.bindings=parse_bindings("Pad0,PadAxis0+");
    auto second=first;second.bindings=parse_bindings("PadAxis0+,Pad0");second.pad_threshold=80;
    auto js0=resolve_input("/dev/input","js0",InputKind::Joystick);
    check(bool(js0),"real js0 identity");
    auto aliases=persistent_controllers();
    auto stable=std::find_if(aliases.begin(),aliases.end(),[&](const auto& path){
      return resolve_input("/dev/input",input_relative(path,InputKind::Joystick),InputKind::Joystick)==js0;
    });
    check(stable!=aliases.end(),"real persistent js0 alias");
    second.pad_path=*stable;second.pad_index=15;
    a.configure(first);b.configure(second);
    wait_until([&]{return a.status().pad_ready&&b.status().pad_ready;},"real shared joystick device");
    check(a.status().pad_session!=0&&a.status().pad_session==b.status().pad_session,"one real joystick session");
    check(a.status().pad_valid==2&&b.status().pad_valid==2,"real joystick capabilities");
    CaptureWorker missing;
    auto absent=first;absent.pad_path="/dev/input/by-id/jkps-fixture-nonexistent";
    missing.configure(absent);std::this_thread::sleep_for(350ms);
    check(!missing.status().pad_ready&&missing.status().pad_session==0,"missing persistent path cannot fall back to available js0");
    missing.shutdown();
    b.shutdown();check(a.status().pad_ready,"remaining joystick subscriber");
    a.shutdown();shutdown_capture_hub();
    std::cout<<"Real numbered/persistent js0 alias session, independent capabilities and missing-device isolation PASS\n";
    return 0;
  }
  if(argc==2&&std::string(argv[1])=="--benchmark-capture"){
    check(std::getenv("JKPS_BENCH_ISOLATED")!=nullptr,"use isolated Xvfb benchmark runner");
    XInitThreads();auto* display=XOpenDisplay(nullptr);check(display,"benchmark display");
    const auto key=XKeysymToKeycode(display,XStringToKeysym("z"));
    using Clock=std::chrono::steady_clock;
    for(int count:{1,4,8}){
      std::vector<std::unique_ptr<CaptureWorker>> workers;
      CaptureConfig config;config.enabled=true;config.bindings=parse_bindings("z,x");
      for(int i=0;i<count;++i){auto worker=std::make_unique<CaptureWorker>();worker->configure(config);workers.push_back(std::move(worker));}
      for(auto& worker:workers){wait_until([&]{return worker->status().keyboard_ready;},"benchmark ready");worker->take();}
      auto session=workers.front()->status().keyboard_session;
      for(auto& worker:workers)check(worker->status().keyboard_session==session,"shared benchmark session");
      RenderSamples latency;
      for(int n=0;n<120;++n){
        const bool down=n%2==0;auto start=Clock::now();
        XTestFakeKeyEvent(display,key,down,0);XSync(display,False);
        std::vector<bool> received(count);int remaining=count;
        while(remaining&&Clock::now()-start<250ms){
          for(int i=0;i<count;++i)if(!received[i]){
            auto batch=workers[i]->take();
            check(!batch.resync&&!batch.lost,"benchmark no overflow");
            for(auto& e:batch.events){
              check(!e.seed&&e.lane==0&&e.down==down&&!received[i],"exact benchmark edge");
              received[i]=true;--remaining;
            }
          }
          if(remaining)std::this_thread::sleep_for(250us);
        }
        check(!remaining,"all subscribers received benchmark transition");
        latency.add(std::chrono::duration<double,std::micro>(Clock::now()-start).count());
        std::this_thread::sleep_for(2ms);
      }
      auto v=latency.summary();
      std::cout<<"CAPTURE subscribers="<<count<<" edges="<<v.count<<" p50_us="<<v.p50<<" p95_us="<<v.p95<<" p99_us="<<v.p99<<" lost=0"<<std::endl;
      for(auto& w:workers)w->shutdown();
    }
    XCloseDisplay(display);shutdown_capture_hub();return 0;
  }
  CaptureBuffer buffer(2,4);
  buffer.append({0,true,100,false});buffer.append({0,false,101,false});
  buffer.append({1,true,102,false});buffer.append({1,false,103,false});
  buffer.append({0,true,104,false});
  auto overflow=buffer.take();
  check(overflow.resync&&overflow.events.size()==2&&overflow.lost==5,"overflow reconciles held state without fabricating presses");
  Model m(2);m.edge(1,true,90);
  apply_capture(m,overflow,0);
  check(m.total==1&&m.keys[0].down&&!m.keys[1].down&&m.keys[1].trails.back().end>=0,"overflow closes stale trails and seeds held state");
  buffer.append({0,false,105,false});buffer.append({1,true,106,false});
  auto next=buffer.take();apply_capture(m,next,106);
  check(m.total==2&&!m.keys[0].down&&m.keys[1].down,"post-reset events counted, older edges reconciled");
  XInitThreads();
  Display* display=XOpenDisplay(nullptr);check(display,"isolated X11 display");
  auto z=XKeysymToKeycode(display,XStringToKeysym("z"));
  auto x=XKeysymToKeycode(display,XStringToKeysym("x"));
  auto key=[&](auto code,bool down){XTestFakeKeyEvent(display,code,down,0);XSync(display,False);};
  CaptureWorker worker;
  CaptureConfig config;config.enabled=true;config.bindings=parse_bindings("z");
  key(z,true);worker.configure(config);
  wait_until([&]{return worker.status().keyboard_ready;},"worker opens XInput without video tick");
  Model actual(1);auto initial=worker.take();apply_capture(actual,initial,0);
  check(actual.keys[0].down&&actual.total==0,"held key seeded on worker");
  key(z,false);
  for(int i=0;i<12;++i){key(z,true);key(z,false);}
  // No video-side drain during the burst.
  wait_until([&]{return worker.status().pending>=25;},"worker collects complete burst without consumer");
  auto burst=worker.take();apply_capture(actual,burst,0);
  check(actual.total==12&&!actual.keys[0].down,"no taps lost between video ticks");
  key(z,true);
  wait_until([&]{return worker.status().pending>=1;},"queued old binding");
  config.bindings=parse_bindings("x");worker.configure(config);
  key(z,false);
  wait_until([&]{return worker.status().keyboard_ready;},"new binding ready");
  Model replacement(1);auto seed=worker.take();apply_capture(replacement,seed,0);
  check(replacement.total==0&&!replacement.keys[0].down,"configuration change retires old events");
  key(z,true);key(z,false);key(x,true);key(x,false);
  wait_until([&]{return worker.status().pending>=2;},"new binding events");
  auto edges=worker.take();apply_capture(replacement,edges,0);
  check(replacement.total==1&&!replacement.keys[0].down,"only new binding captured");
  worker.configure({});
  check(!worker.status().keyboard_ready&&worker.take().events.empty(),"disable immediately clears capture");
  key(x,true);key(x,false);std::this_thread::sleep_for(50ms);
  check(worker.take().events.empty(),"no hidden capture publication");
  worker.configure(config);
  wait_until([&]{return worker.status().keyboard_ready;},"capture resumes after hide");
  key(x,true);wait_until([&]{return worker.status().pending>=2;},"shutdown with pending input");
  worker.shutdown();
  check(!worker.status().keyboard_ready&&worker.take().events.empty(),"shutdown retires queued state");
  key(x,false);
  // Two different binding maps, one physical X11 connection. Attaching
  // another source while a key is held must seed only the new source.
  CaptureWorker a,b;
  config.bindings=parse_bindings("z,x,Return,Enter");a.configure(config);
  wait_until([&]{return a.status().keyboard_ready;},"first shared client");
  Model ma(4);auto batch=a.take();apply_capture(ma,batch,0);
  key(z,true);wait_until([&]{return a.status().pending>=1;},"first shared edge");
  config.bindings=parse_bindings("x,z");b.configure(config);
  wait_until([&]{return b.status().keyboard_ready;},"second shared client");
  check(a.status().keyboard_session!=0&&a.status().keyboard_session==b.status().keyboard_session,"one X11 session for distinct layouts");
  check(a.status().keyboard_valid==3&&b.status().keyboard_valid==2,"alias validation remains per subscriber");
  Model mb(2);batch=b.take();apply_capture(mb,batch,0);
  check(mb.keys[1].down&&mb.total==0,"late subscriber seeds held state");
  batch=a.take();apply_capture(ma,batch,0);
  check(ma.total==1&&ma.keys[0].down,"joining source does not clear existing queued events");
  key(z,false);key(x,true);key(x,false);
  wait_until([&]{return a.status().pending>=3&&b.status().pending>=3;},"fan out same edges");
  batch=a.take();apply_capture(ma,batch,0);
  batch=b.take();apply_capture(mb,batch,0);
  check(ma.total==2&&mb.total==1,"independent lane mappings and counts");
  auto session=a.status().keyboard_session;
  b.configure({});
  key(z,true);key(z,false);
  wait_until([&]{return a.status().pending>=2;},"detach does not interrupt active client");
  check(a.status().keyboard_session==session&&b.take().events.empty(),"independent retirement");
  batch=a.take();apply_capture(ma,batch,0);
  check(ma.total==3,"remaining client preserved");
  config.bindings=parse_bindings("x,z");a.configure(config);
  wait_until([&]{return a.status().keyboard_ready;},"single remaining subscriber reconfigured");
  check(a.status().keyboard_session==session,"atomic reconfiguration preserves physical session");

  // Explicit event mode never silently captures the X server even when
  // another source has an active X11 session.
  CaptureWorker absent,disabled;
  auto ev=config;
  ev.keyboard_backend=KeyboardBackend::Evdev;
  ev.keyboard_path="/dev/input/by-id/jkps-test-missing-keyboard";
  ev.mouse_path="/dev/input/by-id/jkps-test-missing-mouse";
  absent.configure(ev);
  ev.keyboard_backend=KeyboardBackend::Disabled;disabled.configure(ev);
  a.take();
  key(x,true);key(x,false);
  wait_until([&]{return a.status().pending>=2;},"X11 still works alongside event mode");
  check(!absent.status().keyboard_ready&&!disabled.status().keyboard_ready&&
    absent.take().events.empty()&&disabled.take().events.empty(),"event and disabled modes do not receive X11 events");
  absent.shutdown();disabled.shutdown();
  a.shutdown();b.shutdown();
  // Exercise the last-subscriber inactive interval and fresh held-state seed.
  std::this_thread::sleep_for(100ms);
  key(z,true);key(z,false);key(x,true);
  CaptureWorker resumed;resumed.configure(config);
  wait_until([&]{return resumed.status().keyboard_ready;},"reactivate dormant X11 connection");
  check(resumed.status().keyboard_session!=session,"fresh subscription epoch after idle");
  Model fresh(2);batch=resumed.take();apply_capture(fresh,batch,0);
  check(fresh.keys[0].down&&!fresh.keys[1].down&&fresh.total==0,"no inactive-period history replayed");
  key(x,false);resumed.shutdown();
  CaptureStatus before,after;after.mouse={true,true,false,.2,.8,0,100};
  check(!capture_visual_changed(before,after,false)&&capture_visual_changed(before,after,true),"mouse feed alone does not dirty parent");
  after.mouse=before.mouse;after.axes[0]={0,1,1200};
  check(!capture_visual_changed(before,after,false,false)&&capture_visual_changed(before,after,false,true),"analog feed only dirties opted-in presentation");
  after.axes=before.axes;after.relative[0].valid=true;after.relative[0].net=10;
  check(!capture_visual_changed(before,after,false,false,false)&&capture_visual_changed(before,after,false,false,true),"relative-only samples do not dirty ordinary overlay");
  after.keyboard_ready=true;
  check(capture_visual_changed(before,after,false),"normal capture state still dirties parent");
  // Mouse-position capture is explicitly opt-in, even with no key lanes.
  CaptureWorker pointer_a,pointer_b,unrequested;
  CaptureConfig pointer_config;pointer_config.enabled=true;pointer_config.mouse_aim=true;
  pointer_config.keyboard_backend=KeyboardBackend::Disabled;
  pointer_a.configure(pointer_config);pointer_b.configure(pointer_config);
  auto no_pointer=pointer_config;no_pointer.mouse_aim=false;unrequested.configure(no_pointer);
  wait_until([&]{return pointer_a.status().mouse.ready&&pointer_b.status().mouse.ready;},"shared pointer-only session");
  const int screen=DefaultScreen(display);
  const int width=DisplayWidth(display,screen),height=DisplayHeight(display,screen);
  XTestFakeMotionEvent(display,screen,width/4,height*3/4,0);XSync(display,False);
  wait_until([&]{auto p=pointer_a.status().mouse;return std::abs(p.x-.25)<.02&&std::abs(p.y-.75)<.02;},"normalized real X11 pointer");
  wait_until([&]{return pointer_b.status().mouse==pointer_a.status().mouse;},"same sample for both clients");
  check(!unrequested.status().mouse.ready&&!pointer_a.status().keyboard_ready&&pointer_a.take().events.empty(),"no unrequested position or key capture");
  XTestFakeButtonEvent(display,1,True,0);XSync(display,False);
  wait_until([&]{return pointer_a.status().mouse.touch&&pointer_a.status().mouse.pressure==1;},"sampled mouse button");
  XTestFakeButtonEvent(display,1,False,0);XSync(display,False);
  wait_until([&]{return !pointer_b.status().mouse.touch;},"sampled release");
  pointer_a.configure({});check(!pointer_a.status().mouse.ready,"retired pointer subscriber cleared");
  XTestFakeMotionEvent(display,screen,width*3/4,height/4,0);XSync(display,False);
  wait_until([&]{return pointer_b.status().mouse.x>.7;},"remaining subscriber tracks movement");
  check(!pointer_a.status().mouse.ready,"hidden subscriber receives no pointer");
  pointer_b.shutdown();unrequested.shutdown();

  XCloseDisplay(display);shutdown_capture_hub();
  std::cout<<"bounded capture, overflow recovery, real threaded XInput2 and retirement PASS\n";
}
