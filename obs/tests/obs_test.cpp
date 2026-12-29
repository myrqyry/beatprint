#include <cstdlib>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <util/base.h>
#include <util/platform.h>
#include <obs.h>
#include "http_fixture.hpp"
#include "../game_presets.hpp"
#include "../artwork_palette_v1.h"
#include "../character.hpp"
#include "../layout.hpp"
#include "../render_profile.hpp"
#include <sys/resource.h>
#include <unistd.h>
#include <set>
#include <obs-nix-platform.h>
#include <graphics/graphics.h>
#include <graphics/vec4.h>
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <libevdev/libevdev-uinput.h>
#include <linux/input.h>
#include <memory>
#include <array>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <vector>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <sys/socket.h>
#include <sys/un.h>
using namespace std::chrono_literals;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Frame {
  uint32_t w,h;
  std::vector<uint8_t> pixels;
  std::array<uint8_t,4> pixel(int x,int y)const {
    check(x>=0 && y>=0 && static_cast<uint32_t>(x)<w && static_cast<uint32_t>(y)<h,"pixel coordinates");
    auto* p=pixels.data()+(static_cast<size_t>(y)*w+x)*4;
    return {p[0],p[1],p[2],p[3]};
  }
};
Frame frame(obs_source_t* source){
  obs_enter_graphics();
  auto w=obs_source_get_width(source),h=obs_source_get_height(source);
  auto* rt=gs_texrender_create(GS_BGRA,GS_ZS_NONE);
  auto* stage=gs_stagesurface_create(w,h,GS_BGRA);
  check(rt && stage && gs_texrender_begin(rt,w,h),"render target");
  vec4 clear;vec4_zero(&clear);
  gs_clear(GS_CLEAR_COLOR,&clear,0,0);
  gs_ortho(0,float(w),0,float(h),-100,100);
  obs_source_video_render(source);
  gs_texrender_end(rt);
  gs_stage_texture(stage,gs_texrender_get_texture(rt));
  uint8_t* data=nullptr;uint32_t stride=0;
  check(gs_stagesurface_map(stage,&data,&stride),"GPU readback");
  Frame result{w,h,std::vector<uint8_t>(static_cast<size_t>(w)*h*4)};
  for(uint32_t y=0;y<h;++y)std::memcpy(result.pixels.data()+static_cast<size_t>(w)*4*y,data+static_cast<size_t>(stride)*y,static_cast<size_t>(w)*4);
  gs_stagesurface_unmap(stage);
  gs_stagesurface_destroy(stage);gs_texrender_destroy(rt);obs_leave_graphics();
  return result;
}
std::array<uint8_t,4> pixel(obs_source_t* source,int x,int y){return frame(source).pixel(x,y);}
struct WorkerLog {
  log_handler_t previous=nullptr;void* param=nullptr;
  std::atomic<uint64_t> hud_publications=0,hud_shared_views=0,tick_submissions=0,analytics_builds=0,analytics_views=0;
  std::atomic<bool> saw_shared_executor=false;
  std::atomic<bool> saw_worker=false,saw_age=false,saw_fallback=false,saw_warmup=false,saw_sync_deck=false,saw_worker_deck=false;
  WorkerLog(){base_get_log_handler(&previous,&param);base_set_log_handler(handler,this);}
  ~WorkerLog(){base_set_log_handler(previous,param);}
  static void handler(int level,const char* fmt,va_list args,void* data){
    auto& self=*static_cast<WorkerLog*>(data);
    if(std::strstr(fmt,"[jkps-profile]")){
      char line[512];va_list copy;va_copy(copy,args);
      std::vsnprintf(line,sizeof line,fmt,copy);va_end(copy);
      if(const char* count=std::strstr(line,"frame_age count="))
        if(std::strtoull(count+std::strlen("frame_age count="),nullptr,10)>0)self.saw_age=true;
      unsigned long long sh=0,sb=0,wh=0,wb=0;
      if(std::sscanf(line,"[jkps-profile] deck_cache=on sync_hits=%llu sync_builds=%llu uploaded_worker_hits=%llu uploaded_worker_builds=%llu",&sh,&sb,&wh,&wb)==4){
        if(sh&&sb)self.saw_sync_deck=true;
        if(wh)self.saw_worker_deck=true;
      }
      if(std::strstr(line,"raster_executor=shared"))self.saw_shared_executor=true;
      unsigned long long ticks=0,renders=0;
      if(std::sscanf(line,"[jkps-profile] dispatch tick=%llu render=%llu",&ticks,&renders)==2)
        self.tick_submissions+=ticks;
      unsigned long long pubs=0,views=0;
      if(std::sscanf(line,"[jkps-profile] hud publications=%llu shared_views=%llu",&pubs,&views)==2){
        self.hud_publications+=pubs;self.hud_shared_views+=views;
      }
      unsigned long long builds=0,analytic_views=0;
      if(std::sscanf(line,"[jkps-profile] analytics builds=%llu views=%llu",&builds,&analytic_views)==2){
        self.analytics_builds+=builds;self.analytics_views+=analytic_views;
      }
      unsigned long long attempts=0,warmed=0;
      if(std::sscanf(line,"[jkps-profile] warmup attempts=%llu ready=%llu",&attempts,&warmed)==2&&attempts&&warmed)
        self.saw_warmup=true;
      unsigned long long stale=0,watchdog=0;
      if(std::sscanf(line,"[jkps-profile] pacing stale=%llu watchdog=%llu",&stale,&watchdog)==2&&(stale||watchdog))
        self.saw_fallback=true;
      if(const char* count=std::strstr(line,"worker_paint count="))
        if(std::strtoull(count+std::strlen("worker_paint count="),nullptr,10)>0)self.saw_worker=true;
    }
    if(self.previous)self.previous(level,fmt,args,self.param);
  }
};
void relative_encoder_fixture(){
  // Opt-in only: this creates a temporary dedicated dial, not a keyboard
  // or pointing device. No event is sent to an existing device.
  std::unique_ptr<libevdev,decltype(&libevdev_free)> desc(libevdev_new(),libevdev_free);
  libevdev_set_name(desc.get(),"Rhythm Workshop native OBS dial fixture");
  check(libevdev_enable_event_code(desc.get(),EV_REL,REL_DIAL,nullptr)==0,"dial capability");
  check(libevdev_enable_event_code(desc.get(),EV_REL,REL_HWHEEL,nullptr)==0,"second relative channel");
  libevdev_uinput* created=nullptr;
  check(libevdev_uinput_create_from_device(desc.get(),LIBEVDEV_UINPUT_OPEN_MANAGED,&created)==0,"temporary dial device");
  std::unique_ptr<libevdev_uinput,decltype(&libevdev_uinput_destroy)> device(created,libevdev_uinput_destroy);
  const char* node=libevdev_uinput_get_devnode(device.get());check(node,"dial node");
  for(int i=0;i<100&&access(node,R_OK)!=0;++i)std::this_thread::sleep_for(50ms);
  check(access(node,R_OK)==0,"dial read permission");
  auto* d=obs_data_create();obs_data_set_string(d,"keys","z:SCR−,x:SCR+");
  obs_data_set_int(d,"columns",2);obs_data_set_string(d,"companion_deck","arcade");
  obs_data_set_string(d,"input_backend","off");
  obs_data_set_bool(d,"publish_only",true);
  obs_data_set_string(d,"encoder_path",node);obs_data_set_int(d,"encoder_left",REL_DIAL);obs_data_set_int(d,"encoder_right",REL_HWHEEL);
  auto* parent=obs_source_create("jkps.key-overlay","Encoder parent",d,nullptr);
  obs_data_release(d);check(parent,"encoder parent");
  auto make=[&](const char* name,bool relative,bool linked){
    auto* settings=obs_data_create();obs_data_set_string(settings,"keys","z:SCR−,x:SCR+");
    obs_data_set_int(settings,"columns",2);obs_data_set_string(settings,"companion_deck","arcade");
    obs_data_set_string(settings,"input_backend","off");
    obs_data_set_bool(settings,"companion_relative",relative);
    obs_data_set_int(settings,"encoder_counts_left",100);
    if(linked)obs_data_set_string(settings,"companion_link",obs_source_get_uuid(parent));
    else {obs_data_set_string(settings,"encoder_path",node);obs_data_set_int(settings,"encoder_left",REL_DIAL);}
    auto* source=obs_source_create("jkps.companion",name,settings,nullptr);
    obs_data_release(settings);check(source,"encoder companion");obs_source_inc_showing(source);return source;
  };
  obs_source_inc_showing(parent);
  auto* linked=make("Linked encoder",true,true);
  auto* independent=make("Independent encoder",true,false);
  auto* digital=make("Digital-only companion",false,true);
  auto hud=[&](const char* name,const char* panel){
    auto* settings=obs_data_create();obs_data_set_string(settings,"hud_link",obs_source_get_uuid(parent));
    obs_data_set_string(settings,"hud_panel",panel);obs_data_set_int(settings,"hud_width",340);
    auto* source=obs_source_create("jkps.linked-hud",name,settings,nullptr);
    obs_data_release(settings);check(source,"encoder HUD");obs_source_inc_showing(source);return source;
  };
  auto* motion_hud=hud("Encoder motion","encoder-motion");
  auto* stats=hud("Physical stats","stats");
  auto section=[](const Frame& f,int top,int bottom){
    check(bottom<=int(f.h),"encoder HUD height");
    return std::vector<uint8_t>(f.pixels.begin()+size_t(top)*f.w*4,f.pixels.begin()+size_t(bottom)*f.w*4);
  };
  auto crop=[](const Frame& f){
    std::vector<uint8_t> out;
    for(int y=219;y<285;++y)for(int x=158;x<202;++x){auto p=f.pixel(x,y);out.insert(out.end(),p.begin(),p.end());}
    return out;
  };
  std::this_thread::sleep_for(500ms);
  const auto initial_linked=crop(frame(linked)),initial_independent=crop(frame(independent)),initial_digital=crop(frame(digital));
  const auto ready=frame(motion_hud),initial_stats=frame(stats);
  check(ready.w==340&&ready.h==180,"dedicated encoder motion HUD dimensions");
  auto emit=[&](int v,int code=REL_DIAL){
    check(libevdev_uinput_write_event(device.get(),EV_REL,code,v)==0&&
      libevdev_uinput_write_event(device.get(),EV_SYN,SYN_REPORT,0)==0,"emit dial report");
    std::this_thread::sleep_for(350ms);
  };
  emit(25);
  const auto quarter=crop(frame(linked)),independent_quarter=crop(frame(independent));
  check(quarter!=initial_linked&&independent_quarter!=initial_independent,"kernel dial report reaches native linked and independent texture");
  check(crop(frame(digital))==initial_digital,"digital-only child ignores relative reports");
  const auto forward=frame(motion_hud);
  check(section(forward,24,98)!=section(ready,24,98)&&section(forward,100,174)==section(ready,100,174),"left encoder updates only its row");
  emit(-25);
  check(crop(frame(linked))==initial_linked&&crop(frame(independent))==initial_independent,"opposite travel returns both native dials to initial phase");
  const auto reverse=frame(motion_hud);
  check(section(reverse,24,98)!=section(forward,24,98)&&section(reverse,24,98)!=section(ready,24,98),"net-zero phase retains absolute travel");
  emit(11,REL_HWHEEL);
  const auto right=frame(motion_hud);
  check(section(right,24,98)==section(reverse,24,98)&&section(right,100,174)!=section(reverse,100,174),"right encoder independently updates its row");
  check(frame(stats).pixels==initial_stats.pixels,"relative motion does not fabricate physical press statistics");
  emit(25);
  device.reset();std::this_thread::sleep_for(500ms);
  check(crop(frame(linked))!=quarter&&crop(frame(independent))!=independent_quarter,"removed dial clears relative phase");
  auto disconnected=frame(motion_hud);
  check(section(disconnected,24,98)!=section(right,24,98)&&section(disconnected,100,174)!=section(right,100,174),"device removal invalidates both HUD channels");
  for(auto* source:{motion_hud,stats,linked,independent,digital,parent}){obs_source_dec_showing(source);obs_source_release(source);}
  std::cout<<"Native OBS virtual dial -> shared evdev -> linked and independent texture, opt-out and removal PASS\n";
}
void profile_fixture(bool async=false){
  setenv("JKPS_RENDER_PROFILE","1",1);
  auto* d=obs_data_create();
  obs_data_set_string(d,"keys","a:A,s:S,d:D,f:F,g:G,h:H,j:J,k:K,l:L,q:Q,w:W,e:E,r:R,t:T,y:Y,u:U");
  obs_data_set_int(d,"columns",8);obs_data_set_int(d,"key_width",72);
  obs_data_set_int(d,"key_height",52);obs_data_set_int(d,"trail_height",55);
  obs_data_set_bool(d,"graph",true);obs_data_set_bool(d,"rhythm",true);
  obs_data_set_string(d,"animation","none");
  unsetenv("JKPS_ASYNC_OVERLAY");unsetenv("JKPS_DISABLE_TEXT_CACHE");
  if(!async)setenv("JKPS_DISABLE_TEXT_CACHE","1",1);
  auto* reference=obs_source_create("jkps.key-overlay",async?"Synchronous raster fixture":"Uncached raster fixture",d,nullptr);
  unsetenv("JKPS_DISABLE_TEXT_CACHE");
  if(async)setenv("JKPS_ASYNC_OVERLAY","1",1);
  auto* cached=obs_source_create("jkps.key-overlay",async?"Asynchronous raster fixture":"Cached raster fixture",d,nullptr);
  unsetenv("JKPS_ASYNC_OVERLAY");
  obs_data_release(d);check(reference&&cached,"profile sources");
  obs_source_inc_showing(reference);obs_source_inc_showing(cached);
  auto* display=XOpenDisplay(nullptr);check(display!=nullptr,"profile X11");
  std::this_thread::sleep_for(250ms);
  check(frame(reference).pixels==frame(cached).pixels,"native idle pixel parity");
  for(int i=0;i<120;++i){
    const auto key=XKeysymToKeycode(display,XStringToKeysym(i%2?"a":"s"));
    XTestFakeKeyEvent(display,key,True,0);XSync(display,False);
    std::this_thread::sleep_for(22ms);
    if(i%2){frame(cached);frame(reference);}else{frame(reference);frame(cached);}
    XTestFakeKeyEvent(display,key,False,0);XSync(display,False);
    std::this_thread::sleep_for(22ms);
    if(i%2){frame(reference);frame(cached);}else{frame(cached);frame(reference);}
  }
  // Verify eventual exact idle output after histories and totals are reset.
  for(auto* source:{reference,cached}){
    auto* p=obs_source_properties(source);obs_property_button_clicked(obs_properties_get(p,"reset"),source);obs_properties_destroy(p);
  }
  std::this_thread::sleep_for(100ms);
  check(frame(reference).pixels==frame(cached).pixels,"native reset pixel parity");
  XCloseDisplay(display);
  obs_source_dec_showing(reference);obs_source_release(reference);
  obs_source_dec_showing(cached);obs_source_release(cached);
  std::cout<<"Native 16-lane profiling fixture and idle/reset pixel parity PASS\n";
}
void async_companion_fixture(){
  unsetenv("JKPS_DISABLE_DECK_CACHE");
  setenv("JKPS_ASYNC_COMPANION","1",1);setenv("JKPS_RENDER_PROFILE","1",1);
  auto* d=obs_data_create();obs_data_set_string(d,"keys","z:Z,x:X");
  obs_data_set_bool(d,"companion_labels",true);
  obs_data_set_string(d,"key_colors","#ff0000,#00ff00");
  auto* cat=obs_source_create("jkps.companion","Async companion fixture",d,nullptr);
  obs_data_release(d);check(cat,"async companion source");
  obs_source_inc_showing(cat);
  auto* display=XOpenDisplay(nullptr);check(display,"async companion display");
  auto z=XKeysymToKeycode(display,XStringToKeysym("z"));
  std::this_thread::sleep_for(250ms);
  auto red=[](const Frame& f){
    int n=0;
    for(int y=int(f.h*206/320);y<int(f.h*298/320);++y)
      for(int x=int(f.w*14/360);x<int(f.w*180/360);++x){
        auto p=f.pixel(x,y);if(p[2]>150&&p[2]>p[0]+80&&p[2]>p[1]+80)++n;
      }
    return n;
  };
  check(red(frame(cat))==0,"async idle controller");
  XTestFakeKeyEvent(display,z,True,0);XSync(display,False);
  bool active=false;
  for(int i=0;i<30;++i){std::this_thread::sleep_for(16ms);auto next=frame(cat);if(red(next)>1000){active=true;break;}}
  check(active,"async companion updates in render loop");
  for(int i=0;i<20;++i){std::this_thread::sleep_for(17ms);frame(cat);}
  XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
  bool released=false;
  for(int i=0;i<30;++i){std::this_thread::sleep_for(16ms);if(red(frame(cat))==0){released=true;break;}}
  check(released,"async controller release reaches texture");
  // A real two-key chord changes both the finger and expression regions.
  const auto x=XKeysymToKeycode(display,XStringToKeysym("x"));
  XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,x,True,0);XSync(display,False);
  auto settle_chord=[&]{
    Frame f;
    for(int i=0;i<10;++i){std::this_thread::sleep_for(17ms);f=frame(cat);}
    return f;
  };
  auto count_patch=[](const Frame& a,const Frame& b,int x0,int y0,int x1,int y1){
    int n=0;for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x)if(a.pixel(x,y)!=b.pixel(x,y))++n;
    return n;
  };
  auto simple=settle_chord();
  auto* detailed=obs_data_create();obs_data_set_bool(detailed,"companion_fingers",true);
  obs_data_set_string(detailed,"companion_finger_map","L1,L2");
  obs_source_update(cat,detailed);obs_data_release(detailed);
  auto finger=settle_chord();
  check(count_patch(simple,finger,15,205,180,295)>100,"native individual fingers affect tapping deck");
  detailed=obs_data_create();obs_data_set_int(detailed,"companion_expression",100);
  obs_source_update(cat,detailed);obs_data_release(detailed);
  auto focused=settle_chord();
  check(count_patch(finger,focused,105,75,255,150)>100,"native expression changes face");
  detailed=obs_data_create();obs_data_set_bool(detailed,"companion_fingers",false);
  obs_data_set_int(detailed,"companion_expression",0);
  obs_source_update(cat,detailed);obs_data_release(detailed);
  XTestFakeKeyEvent(display,z,False,0);XTestFakeKeyEvent(display,x,False,0);XSync(display,False);
  std::this_thread::sleep_for(300ms);settle_chord();
  // Exercise the actual native source settings and unavailable-device
  // tablet layout without opening or injecting a real desktop device.
  auto old_deck=frame(cat);
  auto* aim=obs_data_create();obs_data_set_string(aim,"companion_aim_hand","right");
  obs_source_update(cat,aim);obs_data_release(aim);
  std::this_thread::sleep_for(100ms);
  auto right=frame(cat);
  check(right.pixel(185,210)!=old_deck.pixel(185,210),"native tablet deck visible");
  aim=obs_data_create();obs_data_set_string(aim,"companion_aim_hand","left");
  obs_source_update(cat,aim);obs_data_release(aim);
  std::this_thread::sleep_for(100ms);
  auto left=frame(cat);
  check(left.pixel(25,210)!=right.pixel(25,210),"native handedness moves tablet");
  // Actual cursor-to-texture readback on the isolated X server.
  auto move=[&](double x,double y){
    const int screen=DefaultScreen(display);
    XTestFakeMotionEvent(display,screen,int((DisplayWidth(display,screen)-1)*x),
      int((DisplayHeight(display,screen)-1)*y),0);XSync(display,False);
  };
  auto patch=[](const Frame& f,int x,int y){
    std::vector<std::array<uint8_t,4>> pixels;
    for(int dy=-10;dy<=10;++dy)for(int dx=-10;dx<=10;++dx)pixels.push_back(f.pixel(x+dx,y+dy));
    return pixels;
  };
  auto settle=[&]{
    Frame f;
    for(int i=0;i<12;++i){std::this_thread::sleep_for(17ms);f=frame(cat);}
    return f;
  };
  aim=obs_data_create();obs_data_set_string(aim,"companion_aim_hand","right");
  obs_data_set_string(aim,"companion_aim_device","mouse");
  obs_source_update(cat,aim);obs_data_release(aim);
  move(.25,.75);auto mouse_left=settle();
  move(.75,.25);auto mouse_right=settle();
  check(patch(mouse_left,229,269)!=patch(mouse_right,229,269)&&
        patch(mouse_left,299,235)!=patch(mouse_right,299,235),"independent mouse moves actual aiming paw");
  // Linked mode must not capture unless the visible parent opts in.
  auto* parent_settings=obs_data_create();obs_data_set_bool(parent_settings,"publish_only",true);
  obs_data_set_string(parent_settings,"keys","");
  auto* parent=obs_source_create("jkps.key-overlay","Mouse feed parent",parent_settings,nullptr);
  obs_data_release(parent_settings);check(parent,"mouse feed parent");
  obs_source_inc_showing(parent);
  aim=obs_data_create();obs_data_set_string(aim,"companion_link",obs_source_get_uuid(parent));
  obs_source_update(cat,aim);obs_data_release(aim);
  move(.25,.75);auto disabled_left=settle();
  move(.75,.25);auto disabled_right=settle();
  check(patch(disabled_left,229,269)==patch(disabled_right,229,269)&&
        patch(disabled_left,299,235)==patch(disabled_right,299,235),"linked mouse never falls back to independent capture");
  parent_settings=obs_data_create();obs_data_set_bool(parent_settings,"mouse_aim_capture",true);
  obs_source_update(parent,parent_settings);obs_data_release(parent_settings);
  move(.25,.75);auto linked_left=settle();
  move(.75,.25);auto linked_right=settle();
  check(patch(linked_left,229,269)!=patch(linked_right,229,269)&&
        patch(linked_left,299,235)!=patch(linked_right,299,235),"linked parent cursor reaches actual texture");
  // A changing loopback provider reaches the actual linked Companion.
  auto payload=[](int state,int time,int combo,int misses,int breaks){
    return std::string(R"({"state":{"number":)")+std::to_string(state)+
      R"(},"beatmap":{"title":"Reaction fixture","time":{"live":)"+std::to_string(time)+
      R"(,"lastObject":10000}},"play":{"combo":{"current":)"+std::to_string(combo)+
      R"(},"hits":{"0":)"+std::to_string(misses)+R"(,"sliderBreaks":)"+std::to_string(breaks)+"}}}";
  };
  jkps_test::HttpFixture game(payload(2,1000,99,0,0));
  aim=obs_data_create();obs_data_set_bool(aim,"companion_reactions",true);
  obs_data_set_string(aim,"companion_aim_hand","off");
  obs_source_update(cat,aim);obs_data_release(aim);
  parent_settings=obs_data_create();obs_data_set_bool(parent_settings,"reaction_feed",true);
  obs_data_set_int(parent_settings,"tosu_port",game.port);
  obs_source_update(parent,parent_settings);obs_data_release(parent_settings);
  auto badge=[&](uint32_t color){
    const auto f=frame(cat);int count=0;
    for(int y=10;y<40;++y)for(int x=240;x<355;++x){
      auto q=f.pixel(x,y);
      if(q[3]>200&&std::abs(int(q[0])-int((color>>16)&255))<12&&
         std::abs(int(q[1])-int((color>>8)&255))<12&&std::abs(int(q[2])-int(color&255))<12)++count;
    }
    return count>20;
  };
  auto wait_badge=[&](uint32_t color,bool wanted){
    for(int i=0;i<70;++i){std::this_thread::sleep_for(17ms);if(badge(color)==wanted)return true;}
    return false;
  };
  for(int i=0;i<40;++i){std::this_thread::sleep_for(17ms);frame(cat);}
  check(game.requests>=2&&!badge(0xff9bdcb0),"linked initial telemetry only seeds reaction");
  game.set_body(payload(2,1200,105,0,0));
  check(wait_badge(0xff9bdcb0,true),"linked milestone reaches native texture");
  game.set_body(payload(2,1400,0,1,0));
  check(wait_badge(0xffe4a1a8,true),"linked real miss reaches native texture");
  obs_source_dec_showing(parent);obs_source_release(parent);
  aim=obs_data_create();obs_data_set_string(aim,"companion_link","");
  obs_data_set_int(aim,"tosu_port",game.port);
  obs_source_update(cat,aim);obs_data_release(aim);
  for(int i=0;i<40;++i){std::this_thread::sleep_for(17ms);frame(cat);}
  check(!badge(0xffe4a1a8),"independent switch does not replay prior miss");
  game.set_body(payload(2,1800,0,2,0));
  check(wait_badge(0xffe4a1a8,true),"independent live miss reaches texture");
  game.set_body(payload(7,10000,0,2,0));
  check(wait_badge(0xff9bdcb0,true),"observed results screen reaches texture");
  aim=obs_data_create();obs_data_set_bool(aim,"companion_reactions",false);obs_source_update(cat,aim);obs_data_release(aim);
  check(wait_badge(0xff9bdcb0,false),"disable retires reaction");
  aim=obs_data_create();obs_data_set_string(aim,"companion_aim_hand","off");
  obs_data_set_string(aim,"companion_link","");
  obs_source_update(cat,aim);obs_data_release(aim);
  // Change dimensions and palette while the worker has outstanding work.
  std::this_thread::sleep_for(110ms);frame(cat);
  auto* settings=obs_data_create();
  obs_data_set_int(settings,"companion_scale",150);
  obs_data_set_string(settings,"character_preset","classic");
  obs_data_set_int(settings,"companion_coat",0xff0011ee);
  obs_source_update(cat,settings);obs_data_release(settings);
  for(int i=0;i<20;++i){
    std::this_thread::sleep_for(17ms);auto f=frame(cat);
    check(f.w==540&&f.h==480,"resize keeps current dimensions");
    auto p=f.pixel(270,93);
    check(p[2]>150&&p[2]>p[1]+70,"retired generation cannot overwrite new palette");
  }
  obs_source_dec_showing(cat);std::this_thread::sleep_for(80ms);
  obs_source_inc_showing(cat);std::this_thread::sleep_for(100ms);
  for(int i=0;i<10;++i){std::this_thread::sleep_for(17ms);frame(cat);}
  obs_source_dec_showing(cat);obs_source_release(cat);XCloseDisplay(display);
  std::cout<<"Native async companion update, resize and visibility fixture PASS\n";
}
void async_overlay_fixture(){
  setenv("JKPS_ASYNC_OVERLAY","1",1);setenv("JKPS_RENDER_PROFILE","1",1);
  auto* d=obs_data_create();obs_data_set_string(d,"keys","z:Z,x:X");
  obs_data_set_int(d,"columns",2);obs_data_set_int(d,"trail_height",55);
  obs_data_set_int(d,"idle",0xff302010);obs_data_set_int(d,"active",0xff00ff00);
  obs_data_set_bool(d,"stats",false);obs_data_set_bool(d,"counts",false);
  auto* array=obs_data_array_create();auto* art=obs_data_create();
  obs_data_set_string(art,"input","z");
  obs_data_set_string(art,"idle",JKPS_TEST_ASSETS "/idle.svg");
  obs_data_set_string(art,"pressed",JKPS_TEST_ASSETS "/pressed.svg");
  obs_data_set_bool(art,"replace",true);obs_data_set_bool(art,"tint",false);
  obs_data_array_push_back(array,art);obs_data_release(art);
  obs_data_set_array(d,"svg_art",array);obs_data_array_release(array);
  auto* source=obs_source_create("jkps.key-overlay","Async overlay fixture",d,nullptr);
  obs_data_release(d);check(source,"async overlay source");
  obs_source_inc_showing(source);
  auto* display=XOpenDisplay(nullptr);check(display,"async overlay display");
  auto z=XKeysymToKeycode(display,XStringToKeysym("z"));
  std::this_thread::sleep_for(250ms);
  const auto idle=frame(source);
  // Compare stable keycap pixels while the timestamped trail is animated.
  auto region_changed=[&](const Frame& f){
    int changed=0;
    for(int y=65;y<130;++y)for(int x=12;x<88;++x)
      if(f.pixel(x,y)!=idle.pixel(x,y))++changed;
    return changed>100;
  };
  XTestFakeKeyEvent(display,z,True,0);XSync(display,False);
  bool active=false;
  for(int i=0;i<40;++i){std::this_thread::sleep_for(16ms);if(region_changed(frame(source))){active=true;break;}}
  check(active,"async SVG pressed frame arrives");
  for(int i=0;i<20;++i){std::this_thread::sleep_for(17ms);frame(source);}
  XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
  bool released=false;
  for(int i=0;i<40;++i){std::this_thread::sleep_for(16ms);if(!region_changed(frame(source))){released=true;break;}}
  check(released,"async SVG idle frame arrives");
  // Let a previous cooldown expire, then submit a held-key frame.
  // Do not invoke the render callback while the job ages beyond its budget.
  std::this_thread::sleep_for(1100ms);
  frame(source);
  XTestFakeKeyEvent(display,z,True,0);XSync(display,False);
  std::this_thread::sleep_for(40ms);
  frame(source);
  std::this_thread::sleep_for(120ms);
  XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
  std::this_thread::sleep_for(40ms);
  check(!region_changed(frame(source)),"stale held frame is rejected; current release renders synchronously");
  // The sync cooldown still presents new input rather than starving the texture.
  XTestFakeKeyEvent(display,z,True,0);XSync(display,False);
  std::this_thread::sleep_for(40ms);
  check(region_changed(frame(source)),"cooldown preserves fresh press");
  XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
  std::this_thread::sleep_for(40ms);
  check(!region_changed(frame(source)),"cooldown preserves fresh release");

  // Queue work, then replace artwork and change the size and color.
  frame(source);
  d=obs_data_create();obs_data_set_int(d,"key_width",100);
  obs_data_set_int(d,"idle",0xff0000ee);
  array=obs_data_array_create();obs_data_set_array(d,"svg_art",array);obs_data_array_release(array);
  obs_source_update(source,d);obs_data_release(d);
  std::this_thread::sleep_for(60ms);
  for(int i=0;i<20;++i){
    auto f=frame(source);check(f.w==224&&f.h==145,"new overlay dimensions");
    auto px=f.pixel(24,85);
    check(px[2]>180&&px[1]<60,"old SVG or stale palette cannot overwrite resized source");
    std::this_thread::sleep_for(17ms);
  }
  auto* props=obs_source_properties(source);
  obs_property_button_clicked(obs_properties_get(props,"reset"),source);obs_properties_destroy(props);
  std::this_thread::sleep_for(50ms);
  const auto reset_frame=frame(source);
  for(int i=0;i<8;++i){std::this_thread::sleep_for(17ms);check(frame(source).pixels==reset_frame.pixels,"reset retires old trail frames");}
  obs_source_dec_showing(source);std::this_thread::sleep_for(80ms);
  obs_source_inc_showing(source);std::this_thread::sleep_for(100ms);frame(source);
  obs_source_dec_showing(source);obs_source_release(source);XCloseDisplay(display);
  std::cout<<"Native async overlay input, SVG, resize, reset and visibility fixture PASS\n";
}
void shared_capture_fixture(){
  unsetenv("JKPS_ASYNC_OVERLAY");
  auto* settings=obs_data_create();
  obs_data_set_string(settings,"keys","z:Z,x:X");
  obs_data_set_int(settings,"columns",2);
  obs_data_set_bool(settings,"stats",false);obs_data_set_bool(settings,"counts",true);
  obs_data_set_int(settings,"trail_height",0);obs_data_set_int(settings,"release_ms",0);
  obs_data_set_string(settings,"animation","none");
  auto* a=obs_source_create("jkps.key-overlay","Shared capture A",settings,nullptr);
  auto* b=obs_source_create("jkps.key-overlay","Shared capture B",settings,nullptr);
  obs_data_release(settings);check(a&&b,"shared capture native sources");
  auto* display=XOpenDisplay(nullptr);check(display,"shared capture X11");
  auto z=XKeysymToKeycode(display,XStringToKeysym("z"));
  auto tap=[&]{
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(25ms);
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(60ms);
  };
  auto reset=[](obs_source_t* s){
    auto* p=obs_source_properties(s);obs_property_button_clicked(obs_properties_get(p,"reset"),s);obs_properties_destroy(p);
  };
  obs_source_inc_showing(a);obs_source_inc_showing(b);
  std::this_thread::sleep_for(250ms);
  auto initial=frame(a);check(initial.pixels==frame(b).pixels,"initial source parity");
  tap();tap();
  auto counted=frame(a);check(counted.pixels==frame(b).pixels&&counted.pixels!=initial.pixels,"shared physical taps reach both native counters");
  reset(a);std::this_thread::sleep_for(80ms);
  check(frame(a).pixels==initial.pixels&&frame(b).pixels==counted.pixels,"reset is source-local");
  obs_source_dec_showing(a);std::this_thread::sleep_for(100ms);
  tap();auto three=frame(b);check(three.pixels!=counted.pixels,"remaining source counts while other hidden");
  XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(60ms);
  obs_source_inc_showing(a);std::this_thread::sleep_for(100ms);
  XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(80ms);
  check(frame(a).pixels==initial.pixels,"late held state does not invent a tap");
  auto four=frame(b);check(four.pixels!=three.pixels,"visible source retains history");
  tap();check(frame(a).pixels!=initial.pixels&&frame(b).pixels!=four.pixels,"both resume independent counters");
  auto before_destroy=frame(b);
  obs_source_dec_showing(a);obs_source_release(a);
  tap();check(frame(b).pixels!=before_destroy.pixels,"remaining source survives peer destruction");
  obs_source_dec_showing(b);obs_source_release(b);XCloseDisplay(display);
  std::cout<<"Native shared capture independent resets, hiding, held initialization and teardown PASS\n";
}
void linked_hud_fixture(){
  setenv("JKPS_RENDER_PROFILE","1",1);
  auto* d=obs_data_create();
  obs_data_set_string(d,"keys","z:Z,x:X");obs_data_set_int(d,"columns",2);
  obs_data_set_int(d,"trail_height",60);obs_data_set_bool(d,"stats",true);
  obs_data_set_bool(d,"graph",true);obs_data_set_bool(d,"rhythm",true);
  obs_data_set_bool(d,"counts",true);obs_data_set_int(d,"release_ms",0);
  obs_data_set_string(d,"animation","none");
  auto* parent=obs_source_create("jkps.key-overlay","HUD parent",d,nullptr);
  obs_data_release(d);check(parent,"HUD parent registered");
  auto make=[&](const char* name,const char* panel,const char* link){
    auto* data=obs_data_create();obs_data_set_string(data,"hud_link",link);
    obs_data_set_string(data,"hud_panel",panel);obs_data_set_int(data,"hud_width",340);
    auto* source=obs_source_create("jkps.linked-hud",name,data,nullptr);
    obs_data_release(data);check(source,"linked HUD registered");obs_source_inc_showing(source);return source;
  };
  const std::string uuid=obs_source_get_uuid(parent);
  auto* stats=make("Linked statistics","stats",uuid.c_str());
  auto* keys=make("Linked keys","keys",uuid.c_str());
  auto* trails=make("Linked trails","trails",uuid.c_str());
  auto* input=make("Linked inputs","input",uuid.c_str());
  auto* graph=make("Linked graph","graph",uuid.c_str());
  auto* rhythm=make("Linked rhythm","rhythm",uuid.c_str());
  auto* holds=make("Linked holds","holds",uuid.c_str());
  auto* game=make("Linked game","game",uuid.c_str());
  auto* map=make("Linked map","map",uuid.c_str());
  auto* tablet=make("Linked tablet","tablet",uuid.c_str());
  auto* artwork=make("Linked artwork","artwork",uuid.c_str());
  auto* image=make("Linked image","image",uuid.c_str());
  auto* judgments=make("Judgments","judgments",uuid.c_str());
  auto* metadata=make("Metadata","metadata",uuid.c_str());
  auto* timing=make("Timing summary","timing-summary",uuid.c_str());
  auto* connection=make("Connection","connection",uuid.c_str());
  auto* balance=make("Balance","lane-balance",uuid.c_str());
  auto* chords=make("Chords","chords",uuid.c_str());
  auto* bursts=make("Bursts","bursts",uuid.c_str());
  auto* lane_holds=make("Lane holds","lane-holds",uuid.c_str());
  auto* cadence=make("Lane cadence","lane-cadence",uuid.c_str());
  auto* streams=make("Streams","streams",uuid.c_str());
  auto* consistency=make("Consistency","consistency",uuid.c_str());
  auto* activity=make("Activity map","activity-map",uuid.c_str());
  auto* rates=make("Input rate","rate-comparison",uuid.c_str());
  auto* peaks=make("Peak history","peak-history",uuid.c_str());
  auto* practice=make("Practice","practice",uuid.c_str());
  auto* wrong=make("Invalid link","stats",obs_source_get_uuid(stats));
  std::this_thread::sleep_for(120ms);
  auto unavailable=frame(stats);check(unavailable.pixels==frame(wrong).pixels,"hidden or non-overlay parent unavailable");
  obs_source_inc_showing(parent);std::this_thread::sleep_for(250ms);
  auto idle=frame(stats);auto idle_keys=frame(keys);auto idle_trails=frame(trails);
  auto idle_balance=frame(balance),idle_chords=frame(chords),idle_bursts=frame(bursts);
  check(idle_balance.h==98&&idle_chords.h==112&&idle_bursts.h==112,"analytics panels have independent geometry");
  auto idle_lane_holds=frame(lane_holds),idle_cadence=frame(cadence),idle_streams=frame(streams);
  auto idle_consistency=frame(consistency);
  auto idle_activity=frame(activity);
  auto idle_rates=frame(rates),idle_peaks=frame(peaks);
  auto idle_practice=frame(practice);check(idle_practice.h==254,"practice geometry");
  check(idle_rates.h==156&&idle_peaks.h==156,"rate comparison and peak history geometry");
  check(idle_activity.w==340&&idle_activity.h==94,"spatial activity map geometry");
  check(idle_consistency.h==154,"interval histogram geometry");
  check(idle_lane_holds.h==142&&idle_cadence.h==118&&idle_streams.h==112,"detailed analytics panel geometry");
  auto blank_lane=idle_balance.pixel(150,36);
  auto blank_burst=idle_bursts.pixel(150,80);
  check(idle.w==340&&idle.h==64&&idle.pixels!=unavailable.pixels,"live stats panel");
  check(idle_keys.w==192&&idle_keys.h==90&&idle_trails.w==192&&idle_trails.h==76,"independent key and trail dimensions");
  check(frame(graph).h==102&&frame(rhythm).h==88&&frame(holds).h==88,"graph and rhythm geometry");
  check(frame(input).w==192&&frame(input).h==150,"combined keys and trails geometry");
  for(auto* p:{game,map,tablet,artwork})check(frame(p).w==340,"optional panel valid fallback");
  auto* props=obs_source_properties(stats);auto* link=obs_properties_get(props,"hud_link");
  bool found=false,cycle=false;for(size_t i=0;i<obs_property_list_item_count(link);++i){
    std::string value=obs_property_list_item_string(link,i);
    found|=value==uuid;cycle|=value==obs_source_get_uuid(stats);
  }
  check(found&&!cycle,"picker only lists regular overlay parents");obs_properties_destroy(props);
  d=obs_data_create();obs_data_set_bool(d,"publish_only",true);obs_source_update(parent,d);obs_data_release(d);
  std::this_thread::sleep_for(100ms);auto hidden_parent=frame(parent);
  check(hidden_parent.w==1&&hidden_parent.h==1&&hidden_parent.pixels==std::vector<uint8_t>(4,0),"data-only parent transparent");
  auto* display=XOpenDisplay(nullptr);check(display,"HUD X11");
  auto z=XKeysymToKeycode(display,XStringToKeysym("z"));
  XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(100ms);
  check(frame(keys).pixels!=idle_keys.pixels&&frame(trails).pixels!=idle_trails.pixels,"same input lights keys and trails");
  auto first_balance=frame(balance),first_burst=frame(bursts);
  auto first_activity=frame(activity);
  auto first_rates=frame(rates);
  check(first_rates.pixel(150,88)!=idle_rates.pixel(150,88)&&first_rates.pixel(150,120)==idle_rates.pixel(150,120),"responsive rate highlights only actual pressed lane");
  check(frame(peaks).pixels!=idle_peaks.pixels,"press reaches peak history");
  check(frame(practice).pixels!=idle_practice.pixels,"practice session receives native captured press");
  check(first_activity.pixel(117,57)!=idle_activity.pixel(117,57)&&
        first_activity.pixel(191,57)==idle_activity.pixel(191,57),"spatial heat follows actual pressed lane only");
  check(first_balance.pixel(150,36)!=blank_lane&&first_balance.pixel(150,60)==idle_balance.pixel(150,60),"native input share highlights only pressed lane");
  check(first_burst.pixel(150,80)!=blank_burst,"native recent burst bar active");
  check(frame(lane_holds).pixels!=idle_lane_holds.pixels,"ongoing physical hold reaches lane statistics");

  XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(100ms);
  auto counted=frame(stats);check(counted.pixels!=idle.pixels,"linked stats receives parent input");
  check(frame(keys).pixels!=idle_keys.pixels,"parent counter persists in key panel");
  std::this_thread::sleep_for(350ms);
  auto settled_burst=frame(bursts);
  check(settled_burst.pixel(150,80)==blank_burst&&settled_burst.pixels!=idle_bursts.pixels,"250 ms burst expires while peak and total retained");
  // A live policy edit reuses retained edges and updates every linked
  // analytics projection without reconnecting input or resetting counts.
  d=obs_data_create();obs_data_set_string(d,"analytics_preset","custom");
  obs_data_set_int(d,"analytics_burst",1000);obs_data_set_int(d,"analytics_window",4);
  obs_source_update(parent,d);obs_data_release(d);
  std::this_thread::sleep_for(100ms);
  check(frame(bursts).pixel(150,80)!=blank_burst,"custom 1000 ms burst recovers retained press");
  check(frame(balance).pixels!=first_balance.pixels,"linked analytics display new shared window");
  d=obs_data_create();obs_data_set_string(d,"analytics_preset","standard");obs_source_update(parent,d);obs_data_release(d);
  std::this_thread::sleep_for(100ms);
  check(frame(bursts).pixel(150,80)==blank_burst,"standard preset restores original burst window");

  auto before_chord=frame(chords);
  auto x=XKeysymToKeycode(display,XStringToKeysym("x"));
  XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,x,True,0);XSync(display,False);
  std::this_thread::sleep_for(70ms);
  XTestFakeKeyEvent(display,z,False,0);XTestFakeKeyEvent(display,x,False,0);XSync(display,False);
  std::this_thread::sleep_for(100ms);
  auto after_chord=frame(chords);
  check(after_chord.pixel(45,80)!=before_chord.pixel(45,80),"distinct-lane XTest chord reaches native ratio bar");
  check(frame(activity).pixel(169,48)!=idle_activity.pixel(169,48),"recent chord connects spatial lane centers");
  check(frame(cadence).pixels!=idle_cadence.pixels,"same-lane press interval reaches cadence panel");
  for(int i=0;i<5;++i){
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(30ms);
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(50ms);
  }
  auto live_stream=frame(streams);
  check(live_stream.pixel(150,80)!=idle_streams.pixel(150,80),"actual rapid input run lights stream bar");
  auto histogram=frame(consistency);
  check(histogram.pixels!=idle_consistency.pixels&&histogram.pixel(64,90)!=idle_consistency.pixel(64,90),
        "actual rapid input intervals populate 50–99 ms histogram bin");
  std::this_thread::sleep_for(400ms);
  auto ended_stream=frame(streams);
  check(frame(activity).pixel(169,48)==idle_activity.pixel(169,48),"chord connection expires without clearing heat");
  check(ended_stream.pixel(150,80)==idle_streams.pixel(150,80)&&ended_stream.pixels!=idle_streams.pixels,
        "stream current expires while longest run remains");
  auto held_before=frame(lane_holds);
  XTestFakeKeyEvent(display,x,True,0);XSync(display,False);std::this_thread::sleep_for(550ms);
  check(frame(lane_holds).pixel(76,93)!=held_before.pixel(76,93),"tracked held time increases second lane occupancy bar");
  XTestFakeKeyEvent(display,x,False,0);XSync(display,False);std::this_thread::sleep_for(100ms);


  obs_source_set_name(parent,"Renamed HUD parent");std::this_thread::sleep_for(50ms);
  check(frame(stats).pixels!=unavailable.pixels,"UUID survives rename");
  props=obs_source_properties(parent);obs_property_button_clicked(obs_properties_get(props,"reset"),parent);obs_properties_destroy(props);
  std::this_thread::sleep_for(100ms);
  check(frame(stats).pixels==idle.pixels&&frame(keys).pixels==idle_keys.pixels&&frame(trails).pixels==idle_trails.pixels,"parent reset clears all linked views");
  check(frame(balance).pixels==idle_balance.pixels&&frame(chords).pixels==idle_chords.pixels&&frame(bursts).pixels==idle_bursts.pixels,"parent reset clears all analytics panels");
  check(frame(lane_holds).pixels==idle_lane_holds.pixels&&frame(cadence).pixels==idle_cadence.pixels&&frame(streams).pixels==idle_streams.pixels,
        "reset clears detailed hold, cadence and stream summaries");
  check(frame(consistency).pixels==idle_consistency.pixels,"reset clears histogram");
  check(frame(activity).pixels==idle_activity.pixels,"reset clears spatial activity");
  check(frame(rates).pixels==idle_rates.pixels&&frame(peaks).pixels==idle_peaks.pixels,"reset clears responsive rate and five minute history");
  check(frame(practice).pixels==idle_practice.pixels,"manual reset clears practice statistics");
  d=obs_data_create();obs_data_set_string(d,"positions","0:0,2:1");obs_source_update(parent,d);obs_data_release(d);
  std::this_thread::sleep_for(100ms);
  check(frame(activity).h==140,"activity map follows custom multirow layout");
  d=obs_data_create();obs_data_set_string(d,"positions","");obs_source_update(parent,d);obs_data_release(d);
  std::this_thread::sleep_for(100ms);
  obs_source_dec_showing(parent);std::this_thread::sleep_for(100ms);
  check(frame(stats).pixels==unavailable.pixels,"hide invalidates data-only parent");
  check(frame(keys).w==idle_keys.w&&frame(keys).h==idle_keys.h,"hidden parent retains last grid geometry");
  XTestFakeKeyEvent(display,z,True,0);XSync(display,False);
  XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
  std::this_thread::sleep_for(100ms);check(frame(stats).pixels==unavailable.pixels,"no independent fallback capture");
  obs_source_inc_showing(parent);std::this_thread::sleep_for(150ms);
  check(frame(stats).pixels==idle.pixels,"resume does not replay hidden input");
  // A same-path SVG reload must invalidate a fully idle linked key panel.
  struct TempSvg {
    char path[64]="/tmp/jkps-hud-svg-XXXXXX";
    TempSvg(){int fd=mkstemp(path);check(fd>=0,"temporary SVG");close(fd);}
    ~TempSvg(){unlink(path);}
    void write(const char* color){
      std::ofstream file(path,std::ios::trunc);
      file<<"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 84 74'><rect width='84' height='74' fill='"<<color<<"'/></svg>";
      check(bool(file),"temporary SVG write");
    }
  } svg;
  svg.write("#ff0000");
  d=obs_data_create();auto* array=obs_data_array_create();auto* entry=obs_data_create();
  obs_data_set_string(entry,"input","z");obs_data_set_string(entry,"idle",svg.path);
  obs_data_set_bool(entry,"replace",true);obs_data_set_bool(entry,"tint",false);
  obs_data_array_push_back(array,entry);obs_data_release(entry);
  obs_data_set_array(d,"svg_art",array);obs_data_array_release(array);
  obs_source_update(parent,d);obs_data_release(d);std::this_thread::sleep_for(120ms);
  auto red=frame(keys).pixel(22,22);check(red[2]>245&&red[1]<10,"linked SVG initial color");
  svg.write("#00ff00");
  props=obs_source_properties(parent);obs_property_button_clicked(obs_properties_get(props,"reload_svg"),parent);obs_properties_destroy(props);
  std::this_thread::sleep_for(120ms);
  auto green=frame(keys).pixel(22,22);check(green[1]>245&&green[2]<10,"idle linked HUD observes same-path SVG reload");

  // Telemetry and artwork must be actual parent data, not merely placeholder panels.
  jkps_test::HttpFixture server(jkps_test::example,jkps_test::artwork_png());
  d=obs_data_create();obs_data_set_bool(d,"tosu",true);obs_data_set_bool(d,"map_view",true);
  obs_data_set_int(d,"tosu_port",server.port);obs_data_set_string(d,"beatmap_artwork_mode","image");
  obs_source_update(parent,d);obs_data_release(d);
  bool ready=false;
  for(int i=0;i<50;++i){
    std::this_thread::sleep_for(50ms);
    auto f=frame(image);auto p=f.pixel(170,50);
    if(f.h==120&&p[2]>200&&p[1]<60&&p[3]>240){ready=true;break;}
  }
  check(ready&&server.art_requests==1,"linked image shares actual parent artwork download");
  // Optional reader must expose the same cached artwork without a second request.
  using PaletteRead=synapse_artwork_palette_reader_v1;
  auto* module=obs_get_module("jkps-overlay");
  auto reader=module?reinterpret_cast<PaletteRead>(os_dlsym(obs_get_module_lib(module),"jkps_artwork_palette_v1")):nullptr;
  synapse_artwork_palette_v1 palette{};
  check(reader&&reader(uuid.c_str(),&palette,sizeof palette),"actual palette reader");
  check(palette.version==1&&palette.size==sizeof palette&&palette.timestamp_ns&&
    (palette.colors[0]&255)>200&&((palette.colors[0]>>8)&255)<80,"real decoded palette accent");
  check(!reader(uuid.c_str(),&palette,sizeof palette-1)&&!reader("bad",&palette,sizeof palette),"reject malformed reader requests");
  check(server.art_requests==1,"palette reader performs no artwork fetch");

  auto metrics=frame(game);auto early=metrics.pixel(92,65),late=metrics.pixel(248,65);
  check(early[0]>early[2]&&late[2]>late[0],"linked telemetry shows actual signed errors");
  check(frame(map).pixel(91,33)[3]>180,"linked map shows actual chart cursor");
  check(frame(artwork).pixel(56,50)[2]>200,"linked card shares image pixels");
  auto j=frame(judgments),m=frame(metadata),t=frame(timing),c=frame(connection);
  check(j.h==104&&m.h==96&&t.h==96&&c.h==96,"four new linked panel dimensions");
  auto early_bar=t.pixel(24,55),late_bar=t.pixel(310,55);
  check(early_bar[0]>early_bar[2]&&late_bar[2]>late_bar[0]&&early_bar[3]>240&&late_bar[3]>240,
        "timing summary reports actual early and late proportions");
  server.set_body(R"({"state":{"number":2},"beatmap":{"title":"Different","mapper":"Mapper","version":"Hard","stats":{"stars":{"total":5.5},"maxCombo":500}},"play":{"score":123456,"hits":{"300":100,"100":2,"50":1,"0":0},"combo":{"max":100},"hitErrorArray":[10,20,30]}})");
  bool updated=false;
  for(int i=0;i<40;++i){
    std::this_thread::sleep_for(50ms);
    if(frame(judgments).pixels!=j.pixels&&frame(metadata).pixels!=m.pixels&&frame(timing).pixels!=t.pixels&&frame(connection).pixels!=c.pixels){updated=true;break;}
  }
  check(updated,"new linked panels render provider changes");
  auto late_only=frame(timing).pixel(24,55);
  check(late_only[2]>late_only[0]&&late_only[3]>240,"new timing sample clears old early distribution");
  server.set_body(jkps_test::example);
  // Same-map refresh after deliberately switching the fixture map may
  // fetch artwork again. Measure steady polling after returning.
  std::this_thread::sleep_for(450ms);
  const auto art_count=server.art_requests.load();
  auto polls=server.requests.load();std::this_thread::sleep_for(650ms);
  check(server.requests-polls<=4&&server.art_requests==art_count,"HUD panels add no extra polling or artwork fetches");
  // Real provider observations drive separate attempt boundaries, not
  // the ordinary parent reset. Results omit play-specific fields.
  d=obs_data_create();obs_data_set_bool(d,"practice_attempts",true);obs_source_update(parent,d);obs_data_release(d);
  auto body=[](int state,int time){
    return std::string("{\"state\":{\"number\":")+std::to_string(state)+
      "},\"beatmap\":{\"title\":\"Practice fixture\",\"time\":{\"live\":"+std::to_string(time)+
      "}},\"play\":{\"mods\":{\"name\":\"HD\"},\"mode\":{\"number\":0}}}";
  };
  auto section=[](const Frame& f,int top,int bottom){
    std::vector<uint8_t> out;
    for(int y=top;y<bottom;++y)for(int x=0;x<f.w;++x){auto p=f.pixel(x,y);out.insert(out.end(),p.begin(),p.end());}
    return out;
  };
  server.set_body(body(5,0));std::this_thread::sleep_for(450ms);
  server.set_body(body(2,100));std::this_thread::sleep_for(450ms);
  auto attempt_start=frame(practice);
  auto* practice_display=XOpenDisplay(nullptr);check(practice_display,"practice X11");
  auto practice_z=XKeysymToKeycode(practice_display,XStringToKeysym("z"));
  XTestFakeKeyEvent(practice_display,practice_z,True,0);XSync(practice_display,False);std::this_thread::sleep_for(70ms);
  XTestFakeKeyEvent(practice_display,practice_z,False,0);XSync(practice_display,False);XCloseDisplay(practice_display);std::this_thread::sleep_for(100ms);
  auto attempt_press=frame(practice);
  check(section(attempt_press,40,99)!=section(attempt_start,40,99)&&section(attempt_press,126,185)!=section(attempt_start,126,185),"captured press updates session and observed attempt");
  server.set_body(body(7,200));std::this_thread::sleep_for(450ms);
  auto result=frame(practice);
  check(section(result,191,228)!=section(attempt_press,191,228),"native results update per-map record");
  server.set_body(body(2,0));std::this_thread::sleep_for(450ms);
  auto retry=frame(practice);
  check(section(retry,40,99)==section(result,40,99)&&section(retry,126,185)==section(attempt_start,126,185)&&
    section(retry,191,228)==section(result,191,228),"retry clears attempt only, keeps session and records");
  d=obs_data_create();obs_data_set_bool(d,"practice_attempts",false);obs_source_update(parent,d);obs_data_release(d);
  d=obs_data_create();obs_data_set_bool(d,"tosu",false);obs_data_set_bool(d,"map_view",false);
  obs_data_set_string(d,"beatmap_artwork_mode","off");obs_source_update(parent,d);obs_data_release(d);
  std::this_thread::sleep_for(350ms);
  check(frame(image).pixel(170,50)[2]<200,"disabled parent artwork cannot remain visible in linked view");
  check(!reader(uuid.c_str(),&palette,sizeof palette),"disabled artwork palette unavailable");
  polls=server.requests.load();std::this_thread::sleep_for(450ms);
  check(server.requests==polls,"HUD does not retain telemetry after parent disables it");

  d=obs_data_create();obs_data_set_string(d,"hud_panel","graph");obs_data_set_int(d,"hud_width",500);obs_source_update(stats,d);obs_data_release(d);
  std::this_thread::sleep_for(100ms);check(frame(stats).w==500&&frame(stats).h==102,"panel change resizes native source");
  d=obs_data_create();obs_data_set_string(d,"hud_panel","stats");obs_data_set_int(d,"hud_width",340);obs_source_update(stats,d);obs_data_release(d);
  obs_source_dec_showing(parent);obs_source_release(parent);std::this_thread::sleep_for(150ms);
  check(frame(stats).pixels==unavailable.pixels,"deleted parent invalidates snapshot");
  for(auto* p:{stats,keys,trails,input,graph,rhythm,holds,game,map,tablet,artwork,image,judgments,metadata,timing,connection,balance,chords,bursts,lane_holds,cadence,streams,consistency,activity,rates,peaks,practice,wrong}){obs_source_dec_showing(p);obs_source_release(p);}
  XCloseDisplay(display);
  std::cout<<"Native linked HUD panel dimensions, parent history, data-only, reset, rename and retirement PASS\n";
}
// Explicit, isolated, paced diagnostic; timings are not CI thresholds.
// Includes CPU-side render target/readback overhead, not display scanout.
void companion_idle_benchmark(){
  check(std::getenv("JKPS_BENCH_ISOLATED"),"isolated X11 benchmark");
  setenv("JKPS_RENDER_PROFILE","1",1);
  unsetenv("JKPS_ASYNC_COMPANION");
  auto* d=obs_data_create();obs_data_set_string(d,"keys","z:Z,x:X");
  obs_data_set_string(d,"key_colors","#ff0000,#00ff00");
  obs_data_set_bool(d,"companion_sleep",true);
  auto* cat=obs_source_create("jkps.companion","Idle cadence benchmark",d,nullptr);
  obs_data_release(d);check(cat,"idle benchmark source");
  obs_source_inc_showing(cat);
  auto* display=XOpenDisplay(nullptr);check(display,"isolated X display");
  auto key=XKeysymToKeycode(display,XStringToKeysym("z"));
  using Clock=std::chrono::steady_clock;
  auto cpu=[](){rusage r{};getrusage(RUSAGE_SELF,&r);return double(r.ru_utime.tv_sec+r.ru_stime.tv_sec)+(r.ru_utime.tv_usec+r.ru_stime.tv_usec)/1e6;};
  std::this_thread::sleep_for(300ms);
  frame(cat);
  auto phase=[&](const char* name){
    auto prev=frame(cat);int changes=0;
    auto start=Clock::now();const auto initial_cpu=cpu();
    for(int i=1;i<=120;++i){
      std::this_thread::sleep_until(start+i*16667us);
      auto next=frame(cat);if(next.pixels!=prev.pixels)++changes;
      prev=std::move(next);
    }
    std::cout<<"IDLE_BENCH phase="<<name<<" frames=120 changed="<<changes
      <<" cpu_pct="<<100*(cpu()-initial_cpu)/std::chrono::duration<double>(Clock::now()-start).count()<<std::endl;
  };
  phase("awake");std::this_thread::sleep_for(12000ms);phase("asleep");
  auto red=[](const Frame& f){auto p=f.pixel(25,250);return p[2]>150&&p[2]>p[1]+80&&p[2]>p[0]+80;};
  auto transition=[&](bool down){
    auto start=Clock::now();XTestFakeKeyEvent(display,key,down,0);XSync(display,False);
    for(int i=0;i<60;++i){
      if(red(frame(cat))==down){
        std::cout<<"IDLE_BENCH edge="<<down<<" readback_us="<<std::chrono::duration<double,std::micro>(Clock::now()-start).count()<<std::endl;
        return;
      }
      std::this_thread::sleep_for(5ms);
    }
    check(false,"wake input transition observed");
  };
  transition(true);transition(false);
  XCloseDisplay(display);obs_source_dec_showing(cat);obs_source_release(cat);obs_wait_for_destroy_queue();
}
void tosu_ws_fixture(){
  auto* port=std::getenv("JKPS_TOSU_TEST_PORT");check(port,"local tosu fixture port");
  auto* d=obs_data_create();
  obs_data_set_bool(d,"publish_only",true);obs_data_set_bool(d,"tosu",true);
  obs_data_set_bool(d,"map_view",true);obs_data_set_bool(d,"reaction_feed",true);
  obs_data_set_string(d,"keys","");obs_data_set_int(d,"tosu_port",std::stoi(port));
  auto* parent=obs_source_create("jkps.key-overlay","Socket parent",d,nullptr);
  obs_data_release(d);check(parent,"socket parent registered");
  auto make_hud=[&](const char* panel){
    auto* data=obs_data_create();obs_data_set_string(data,"hud_link",obs_source_get_uuid(parent));
    obs_data_set_string(data,"hud_panel",panel);obs_data_set_int(data,"hud_width",340);
    auto* source=obs_source_create("jkps.linked-hud",panel,data,nullptr);
    obs_data_release(data);check(source,"socket HUD registered");obs_source_inc_showing(source);return source;
  };
  auto* game=make_hud("game");auto* map=make_hud("map");
  d=obs_data_create();obs_data_set_string(d,"companion_link",obs_source_get_uuid(parent));
  obs_data_set_bool(d,"companion_reactions",true);
  auto* cat=obs_source_create("jkps.companion","Socket companion",d,nullptr);
  obs_data_release(d);check(cat,"socket companion registered");
  obs_source_inc_showing(cat);obs_source_inc_showing(parent);
  auto wait=[&](auto condition,const char* message){
    for(int i=0;i<200;++i){if(condition())return;std::this_thread::sleep_for(20ms);}
    check(false,message);
  };
  auto hit_marks=[](const Frame& f){
    if(f.w!=340||f.h<85)return false;
    auto a=f.pixel(92,65),b=f.pixel(248,65);
    return a[0]>a[2]&&a[3]>40&&b[2]>b[0]&&b[3]>100;
  };
  auto rest_badge=[](const Frame& f){
    int count=0;
    if(f.w!=360||f.h!=320)return false;
    for(int y=10;y<40;++y)for(int x=240;x<355;++x){
      auto q=f.pixel(x,y);
      if(q[3]>200&&std::abs(int(q[0])-187)<12&&std::abs(int(q[1])-190)<12&&std::abs(int(q[2])-217)<12)++count;
    }
    return count>20;
  };
  wait([&]{return hit_marks(frame(game));},"WebSocket hit-error marks in linked HUD texture");
  auto socket_frame=frame(game);
  wait([&]{auto f=frame(map);return f.w==340&&f.h>45&&f.pixel(91,45)[3]>180;},"WebSocket map cursor reaches linked texture");
  wait([&]{return rest_badge(frame(cat));},"WebSocket break reaches linked Companion texture");
  auto* patch=obs_data_create();obs_data_set_bool(patch,"reaction_rest",false);
  obs_source_update(cat,patch);obs_data_release(patch);
  wait([&]{return !rest_badge(frame(cat));},"disabling rest clears active native reaction");
  wait([&]{auto f=frame(game);return !hit_marks(f)&&f.h==socket_frame.h&&f.pixel(50,104)[3]>180;},
       "HTTP fallback replaces old hit errors while retaining progress");
  wait([&]{return !rest_badge(frame(cat));},"fallback retires previous break reaction");
  for(auto* source:{game,map,cat,parent}){obs_source_dec_showing(source);obs_source_release(source);}
  obs_wait_for_destroy_queue();
  std::cout<<"Native tosu WebSocket -> linked HUD, break reaction, HTTP fallback PASS\n";
}

void chart_clock_fixture(){
  auto* port=std::getenv("JKPS_SC_TEST_PORT");check(port,"SC clock fixture port");
  auto* d=obs_data_create();
  obs_data_set_bool(d,"chart_clock",true);obs_data_set_int(d,"chart_age_ms",15);
  obs_data_set_bool(d,"rhythm",true);obs_data_set_int(d,"subdivision",4);
  obs_data_set_bool(d,"show_keys",false);obs_data_set_bool(d,"stats",false);
  obs_data_set_int(d,"graph_color",0xff00ff00);
  obs_data_set_string(d,"keys","z:Z,x:X");
  obs_data_set_string(d,"telemetry_provider","sc");obs_data_set_int(d,"sc_port",std::stoi(port));
  auto* parent=obs_source_create("jkps.key-overlay","Chart clock fixture",d,nullptr);
  obs_data_release(d);check(parent,"chart parent");
  d=obs_data_create();obs_data_set_string(d,"hud_link",obs_source_get_uuid(parent));
  obs_data_set_string(d,"hud_panel","chart-timing");
  auto* hud=obs_source_create("jkps.linked-hud","Chart timing fixture",d,nullptr);
  obs_data_release(d);check(hud,"chart HUD");
  obs_source_inc_showing(parent);obs_source_inc_showing(hud);
  auto has_grid=[](const Frame& f){
    if(f.h<68)return false;
    int green=0;
    for(int y=39;y<65;++y)for(int x=50;x<int(f.w)-8;++x){
      auto p=f.pixel(x,y);
      if(p[1]>p[0]+15&&p[1]>p[2]+15&&p[3]>10)++green;
    }
    return green>20;
  };
  auto wait=[&](auto condition,const char* label){
    for(int i=0;i<200;++i){if(condition())return;std::this_thread::sleep_for(30ms);}
    check(false,label);
  };
  wait([&]{return frame(hud).h==180;},"native chart HUD geometry");
  wait([&]{return has_grid(frame(parent));},"bounded chart ticks painted through actual SC transport");
  const auto active=frame(hud);
  wait([&]{return !has_grid(frame(parent));},"break clears native chart ticks");
  check(frame(hud).pixels!=active.pixels,"chart HUD reflects break/holdover");
  obs_source_dec_showing(hud);obs_source_release(hud);
  obs_source_dec_showing(parent);obs_source_release(parent);obs_wait_for_destroy_queue();
  std::cout<<"Native SC clock, linked HUD, timeline projection and break clearing PASS\n";
}

void appbridge_fixture(){
  char tmp[]="/tmp/jkps-native-obs-XXXXXX";check(mkdtemp(tmp)!=nullptr,"isolated native runtime");
  struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code e;std::filesystem::remove_all(path,e);}} cleanup{tmp};
  check(setenv("XDG_RUNTIME_DIR",tmp,1)==0,"native runtime configured");
  auto* d=obs_data_create();
  obs_data_set_bool(d,"publish_only",true);obs_data_set_bool(d,"tosu",true);obs_data_set_bool(d,"map_view",true);
  obs_data_set_string(d,"telemetry_provider","appbridge");
  obs_data_set_string(d,"keys","");obs_data_set_int(d,"active",0xff00ff00);
  auto* parent=obs_source_create("jkps.key-overlay","Native rhythm parent",d,nullptr);
  obs_data_release(d);check(parent,"native parent");
  d=obs_data_create();obs_data_set_string(d,"hud_link",obs_source_get_uuid(parent));
  obs_data_set_string(d,"hud_panel","game");obs_data_set_int(d,"hud_width",340);
  auto* game=obs_source_create("jkps.linked-hud","Native rhythm HUD",d,nullptr);
  obs_data_release(d);check(game,"native HUD");
  d=obs_data_create();obs_data_set_string(d,"hud_link",obs_source_get_uuid(parent));
  obs_data_set_string(d,"hud_panel","map");obs_data_set_int(d,"hud_width",340);
  auto* rhythm=obs_source_create("jkps.linked-hud","Native rhythm features",d,nullptr);
  obs_data_release(d);check(rhythm,"native feature HUD");
  obs_source_inc_showing(game);obs_source_inc_showing(rhythm);obs_source_inc_showing(parent);
  auto wait=[&](auto condition,const char* message){
    for(int i=0;i<200;++i){if(condition())return;std::this_thread::sleep_for(20ms);}check(false,message);
  };
  auto path=cleanup.path/"appbridge-rhythm-v1.sock";
  wait([&]{return std::filesystem::is_socket(path);},"native OBS owns the datagram socket");
  int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);check(fd>=0,"native test sender");
  sockaddr_un addr{};addr.sun_family=AF_UNIX;std::strcpy(addr.sun_path,path.c_str());
  auto send=[&](int seq,int mask,const char* mode,const char* session){
    std::string packet="{\"version\":1,\"sequence\":"+std::to_string(seq)+",\"source_ns\":"+std::to_string(seq*100)+
      ",\"input_mask\":"+std::to_string(mask)+",\"mode\":\""+mode+"\",\"session\":\""+session+
      R"(", "score":123456,"combo":23,"judged_count":25,"miss_count":2,"map_time_ms":42,"accuracy":0.96,"health":0.8,"beat":0.5,"phase":0.25,"energy":0.4,"bass":0.5,"mids":0.6,"highs":0.7,"onset":0.8,"replay":false,"paused":false,"fever":false,"kiai":true,"has_audio":true})";
    check(sendto(fd,packet.data(),packet.size(),0,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))==ssize_t(packet.size()),"native OBS datagram");
  };
  const auto active=[](const Frame& f,int x,int y){auto p=f.pixel(x,y);return p[1]>150&&p[1]>p[0]+60&&p[1]>p[2]+60;};
  send(1,1,"groovecoaster","aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
  wait([&]{auto f=frame(game);return f.w==340&&f.h>=100&&active(f,35,78)&&!active(f,250,78)&&active(f,120,47);},"native Groove Coaster health and primary input rendered");
  wait([&]{auto f=frame(rhythm);return f.w==340&&f.h>=100&&active(f,35,26)&&active(f,25,65);},"native beat and energy features render in map HUD");
  send(2,2,"groovecoaster","aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
  wait([&]{auto f=frame(game);return !active(f,35,78)&&active(f,250,78);},"secondary input replaces primary without reconnect");
  wait([&]{auto f=frame(game);return !active(f,250,78)&&!active(f,120,47);},"expired telemetry clears HUD");
  send(1,128,"musicdiver","bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
  wait([&]{auto f=frame(game);return active(f,303,78)&&!active(f,35,78);},"native Music Diver eight-key mask rendered");
  ::close(fd);
  for(auto* source:{game,rhythm,parent}){obs_source_dec_showing(source);obs_source_release(source);}
  obs_wait_for_destroy_queue();
  wait([&]{return !std::filesystem::exists(path);},"native OBS socket released");
  std::cout<<"Native AppBridge -> actual linked OBS HUD texture and stale clearing PASS\n";
}
void scaling_benchmark(const std::string& mode){
  check(std::getenv("JKPS_BENCH_ISOLATED")!=nullptr,"use isolated Xvfb benchmark runner");
  const bool linked=mode=="--bench-linked";
  const bool cold=mode=="--bench-cold"||mode=="--bench-cold-sync";
  const bool async=mode=="--bench-async"||mode=="--bench-async-four"||mode=="--bench-async-eight"||mode=="--bench-cold";
  const int count=mode=="--bench-async-eight"?8:(mode=="--bench-four"||mode=="--bench-async-four")?4:1;
  setenv("JKPS_RENDER_PROFILE","1",1);unsetenv("JKPS_DISABLE_TEXT_CACHE");
  if(async)setenv("JKPS_ASYNC_OVERLAY","1",1);else unsetenv("JKPS_ASYNC_OVERLAY");
  auto* d=obs_data_create();
  obs_data_set_string(d,"keys","z:Z,x:X,d:D,f:F,g:G,h:H,j:J,k:K,l:L,q:Q,w:W,e:E,r:R,t:T,y:Y,u:U");
  obs_data_set_int(d,"columns",8);obs_data_set_int(d,"key_width",72);
  obs_data_set_int(d,"key_height",52);obs_data_set_int(d,"trail_height",55);
  obs_data_set_bool(d,"graph",true);obs_data_set_bool(d,"rhythm",true);
  obs_data_set_int(d,"idle",0xff302010);obs_data_set_int(d,"active",0xff00ff00);
  obs_data_set_int(d,"release_ms",0);obs_data_set_string(d,"animation","none");
  obs_data_set_bool(d,"publish_only",linked);
  std::vector<obs_source_t*> sources;
  for(int i=0;i<count;++i){
    auto name="Benchmark overlay "+std::to_string(i);
    auto* source=obs_source_create("jkps.key-overlay",name.c_str(),d,nullptr);
    check(source,"benchmark source");sources.push_back(source);obs_source_inc_showing(source);
  }
  obs_data_release(d);
  if(linked)for(auto* panel:{"input","stats","graph","rhythm"}){
    auto* data=obs_data_create();obs_data_set_string(data,"hud_link",obs_source_get_uuid(sources.front()));
    obs_data_set_string(data,"hud_panel",panel);obs_data_set_int(data,"hud_width",340);
    auto* source=obs_source_create("jkps.linked-hud",panel,data,nullptr);
    obs_data_release(data);check(source,"benchmark linked panel");sources.push_back(source);obs_source_inc_showing(source);
  }
  auto* display=XOpenDisplay(nullptr);check(display,"benchmark display");
  auto key=XKeysymToKeycode(display,XStringToKeysym("z"));
  std::this_thread::sleep_for(300ms);
  // Allocate reusable native render targets once (only the input panel is
  // read back each frame). The other sources still execute their draw path.
  const size_t target=linked?1:0;
  struct Target{gs_texrender_t* rt;gs_stagesurf_t* stage;uint32_t w,h;};
  std::vector<Target> targets;
  obs_enter_graphics();
  for(size_t i=0;i<sources.size();++i){
    auto w=obs_source_get_width(sources[i]),h=obs_source_get_height(sources[i]);
    auto* rt=gs_texrender_create(GS_BGRA,GS_ZS_NONE);
    auto* stage=i==target?gs_stagesurface_create(w,h,GS_BGRA):nullptr;
    check(rt&&w&&h&&(i!=target||(stage&&w>20&&h>75)),"benchmark targets");
    targets.push_back({rt,stage,w,h});
  }
  obs_leave_graphics();
  auto draw=[&]{
    bool green=false;
    obs_enter_graphics();
    for(size_t i=0;i<sources.size();++i){
      auto& t=targets[i];gs_texrender_reset(t.rt);
      check(gs_texrender_begin(t.rt,t.w,t.h),"benchmark draw");
      vec4 clear;vec4_zero(&clear);gs_clear(GS_CLEAR_COLOR,&clear,0,0);
      gs_ortho(0,float(t.w),0,float(t.h),-100,100);
      obs_source_video_render(sources[i]);gs_texrender_end(t.rt);
      if(t.stage){
        gs_stage_texture(t.stage,gs_texrender_get_texture(t.rt));
        uint8_t* pixels=nullptr;uint32_t stride=0;
        check(gs_stagesurface_map(t.stage,&pixels,&stride),"benchmark readback");
        const auto* p=pixels+stride*75+20*4;
        green=p[1]>200&&p[2]<60&&p[0]<60&&p[3]>240;
        gs_stagesurface_unmap(t.stage);
      }
    }
    obs_leave_graphics();return green;
  };
  using Clock=std::chrono::steady_clock;
  auto cpu=[](){rusage r{};getrusage(RUSAGE_SELF,&r);return double(r.ru_utime.tv_sec+r.ru_stime.tv_sec)+(r.ru_utime.tv_usec+r.ru_stime.tv_usec)/1e6;};
  auto rss=[](){std::ifstream f("/proc/self/statm");long total=0,resident=0;f>>total>>resident;return resident*sysconf(_SC_PAGESIZE)/1024;};
  for(int i=0;i<12;++i){check(!draw(),"warmup idle");std::this_thread::sleep_for(17ms);}
  auto threads=[](){
    std::ifstream f("/proc/self/status");std::string line;
    while(std::getline(f,line))if(line.starts_with("Threads:"))return std::stoi(line.substr(8));
    return 0;
  };
  for(bool active:{false,true}){
    jkps::RenderSamples render,latency;
    auto start=Clock::now();auto cpu_start=cpu();
    const auto period=16667us;auto peak=rss();auto initial_rss=peak;int peak_threads=threads();
    int missed=0,observed=0,expected=0,timeouts=0;bool down=false,pending=false,last_green=false,eligible=false;
    Clock::time_point sent{};
    const int frames=active?(cold?120:360):120;
    for(int i=0;i<frames;++i){
      auto deadline=start+period*i;
      // Vary injection phase within a frame period, with a six-frame
      // hold/release cadence. No input is sent to the user's X server.
      if(active&&i%(cold?18:6)==1){
        if(pending){
          ++timeouts;std::cerr<<"Transition not observed: "<<mode<<" edge "<<expected<<" expected_down="<<down<<" at frame "<<i<<"\n";
        }
        auto phase=std::chrono::microseconds(1000+((i/6)*7919)%14000);
        std::this_thread::sleep_until(deadline-phase);
        down=!down;pending=true;eligible=last_green!=down;sent=Clock::now();++expected;
        XTestFakeKeyEvent(display,key,down,0);XSync(display,False);
      }
      std::this_thread::sleep_until(deadline);
      auto begin=Clock::now();bool green=draw();auto end=Clock::now();
      render.add(std::chrono::duration<double,std::micro>(end-begin).count());
      if(end>deadline+period)++missed;
      if(pending&&eligible&&green==down){
        const auto lag=std::chrono::duration<double,std::micro>(end-sent).count();
        latency.add(lag);pending=false;++observed;
        if(cold)std::cout<<"COLD mode="<<mode<<" edge="<<expected<<" down="<<down<<" readback_us="<<lag<<std::endl;
      }
      last_green=green;
      if(i%30==0){peak=std::max(peak,rss());peak_threads=std::max(peak_threads,threads());}
    }
    if(pending)++timeouts;
    check(observed+timeouts==expected,"benchmark accounted for every transition");
    auto elapsed=std::chrono::duration<double>(Clock::now()-start).count();
    auto work=render.summary(),lag=latency.summary();
    std::cout<<"BENCH mode="<<mode<<" phase="<<(active?"active":"idle")<<" sources="<<sources.size()
      <<" frames="<<frames<<" cpu_pct="<<100*(cpu()-cpu_start)/elapsed<<" rss_start_kib="<<initial_rss
      <<" rss_peak_kib="<<std::max(peak,rss())<<" peak_threads="<<std::max(peak_threads,threads())<<" draw_p50_us="<<work.p50<<" draw_p95_us="<<work.p95
      <<" draw_p99_us="<<work.p99<<" deadlines_missed="<<missed<<" transitions="<<observed
      <<" transitions_missed="<<timeouts<<" readback_p50_us="<<lag.p50<<" readback_p95_us="<<lag.p95<<" readback_p99_us="<<lag.p99<<std::endl;
  }
  obs_enter_graphics();for(auto& t:targets){if(t.stage)gs_stagesurface_destroy(t.stage);gs_texrender_destroy(t.rt);}obs_leave_graphics();
  XTestFakeKeyEvent(display,key,False,0);XSync(display,False);
  XCloseDisplay(display);for(auto* source:sources){obs_source_dec_showing(source);obs_source_release(source);}
  obs_wait_for_destroy_queue();
}
int main(int argc,char** argv){
  try{
    check(argc==3||(argc==4&&(std::string_view(argv[3]).starts_with("--bench-")||std::string(argv[3])=="--profile"||std::string(argv[3])=="--async-companion"||std::string(argv[3])=="--async-overlay"||std::string(argv[3])=="--profile-async-overlay"||std::string(argv[3])=="--shared-capture"||std::string(argv[3])=="--linked-hud"||std::string(argv[3])=="--tosu-ws"||std::string(argv[3])=="--appbridge"||std::string(argv[3])=="--chart-clock"||std::string(argv[3])=="--probe-relative")),"module and data paths");
    XInitThreads();obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
    check(obs_startup("en-US",nullptr,nullptr),"obs startup");
    obs_video_info v{};
    v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;
    v.base_width=640;v.base_height=480;v.output_width=640;v.output_height=480;
    v.output_format=VIDEO_FORMAT_BGRA;v.colorspace=VIDEO_CS_SRGB;v.range=VIDEO_RANGE_FULL;v.scale_type=OBS_SCALE_BILINEAR;
    check(obs_reset_video(&v)==OBS_VIDEO_SUCCESS,"OBS OpenGL initialization");
    obs_module_t* module=nullptr;
    check(obs_open_module(&module,argv[1],argv[2])==MODULE_SUCCESS && obs_init_module(module),"module registration");
    if(argc==4){
      const std::string mode=argv[3];WorkerLog log;
      if(mode=="--tosu-ws"){tosu_ws_fixture();obs_shutdown();return 0;}
      if(mode=="--appbridge"){appbridge_fixture();obs_shutdown();return 0;}
      if(mode=="--chart-clock"){chart_clock_fixture();obs_shutdown();return 0;}
      if(mode=="--probe-relative"){relative_encoder_fixture();obs_shutdown();return 0;}
      if(mode.starts_with("--bench-")){
        if(mode=="--bench-companion-idle"){companion_idle_benchmark();obs_shutdown();return 0;}
        check(mode=="--bench-single"||mode=="--bench-four"||mode=="--bench-linked"||mode=="--bench-async"||mode=="--bench-async-four"||mode=="--bench-async-eight"||mode=="--bench-cold"||mode=="--bench-cold-sync","known benchmark mode");
        scaling_benchmark(mode);obs_shutdown();return 0;
      }
      if(mode=="--profile")profile_fixture();
      else if(mode=="--profile-async-overlay")profile_fixture(true);
      else if(mode=="--async-companion")async_companion_fixture();
      else if(mode=="--shared-capture")shared_capture_fixture();
      else if(mode=="--linked-hud")linked_hud_fixture();
      else async_overlay_fixture();
      obs_shutdown();
      if(mode!="--profile"&&mode!="--shared-capture"&&mode!="--linked-hud"){
        check(log.saw_worker,"actual worker-rendered frame must be uploaded");
        check(log.saw_age,"worker frame-age diagnostics");
        check(log.saw_warmup,"actual worker prewarming exercised");
        check(log.tick_submissions>0,"native tick dispatch actually used");
        if(const auto* env=std::getenv("JKPS_SHARED_RASTER_WORKERS");env&&std::string_view(env)=="1")
          check(log.saw_shared_executor,"native shared executor exercised");
      }
      if(mode=="--linked-hud"){
        check(log.hud_publications>0&&log.hud_shared_views>log.hud_publications,"native multiple HUDs reuse parent publication");
        check(log.analytics_builds>0&&log.analytics_views>log.analytics_builds&&log.analytics_builds<=log.hud_publications,"linked analytics reuse one summary per publication");
        std::cout<<"ANALYTICS_SHARING builds="<<log.analytics_builds<<" views="<<log.analytics_views<<std::endl;
        std::cout<<"HUD_SHARING parent_publications="<<log.hud_publications<<" shared_projections="<<log.hud_shared_views<<std::endl;
      }
      if(mode=="--async-companion")check(log.saw_sync_deck&&log.saw_worker_deck,"native synchronous and uploaded worker deck cache hits");
      if(mode=="--async-overlay")check(log.saw_fallback,"native stale-frame or watchdog fallback exercised");
      return 0;
    }
    auto* d=obs_data_create();obs_data_set_string(d,"keys","z:Z");obs_data_set_bool(d,"stats",false);
    obs_data_set_int(d,"trail_height",100);obs_data_set_int(d,"idle",0xff302010);obs_data_set_int(d,"active",0xff00ff00);
    auto* source=obs_source_create("jkps.key-overlay","Overlay smoke test",d,nullptr);obs_data_release(d);
    check(source!=nullptr,"source creation");
    obs_source_inc_showing(source);std::this_thread::sleep_for(200ms);
    check(obs_source_get_width(source)==100 && obs_source_get_height(source)==190,"native dimensions");
    auto outside=pixel(source,1,1),idle=pixel(source,20,125);
    check(outside[3]==0,"transparent background");
    check(idle[3]>245 && idle[1]<80,"idle key rendered");
    auto* display=XOpenDisplay(nullptr);check(display!=nullptr,"input test display");
    auto z=XKeysymToKeycode(display,XStringToKeysym("z"));
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(100ms);
    auto active=pixel(source,20,125);
    check(active[1]>220 && active[3]>245,"keypress updates real OBS texture");
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(100ms);
    auto released=pixel(source,20,125);
    check(released==idle,"release returns to idle");
    bool trail=false;for(int y=70;y<105;y+=5){auto p=pixel(source,30,y);if(p[1]>80 && p[3]>0)trail=true;}
    check(trail,"released input leaves animated trail");
    // Exercise native Properties callbacks rather than only programmatically setting fields.
    auto* properties=obs_source_properties(source);
    auto* settings=obs_data_create();
    obs_data_set_string(settings,"preset","wasd");
    check(obs_property_modified(obs_properties_get(properties,"preset"),settings),"WASD preset callback");
    check(std::string(obs_data_get_string(settings,"positions"))=="1:0,0:1,1:1,2:1,0:2:3,3:1,4:0,5:0","WASD explicit placement");
    obs_data_set_string(settings,"key_colors","#ff0000,#00ffff");
    obs_data_set_string(settings,"appearance","rose");
    check(obs_property_modified(obs_properties_get(properties,"appearance"),settings),"appearance preset callback");
    check(std::string(obs_data_get_string(settings,"style"))=="soft" && obs_data_get_int(settings,"release_ms")==120,"appearance changes real settings");
    check(std::string(obs_data_get_string(settings,"key_colors"))=="#ff0000,#00ffff","appearance preserves explicit accents");
    check(obs_properties_get(properties,"appearance_group")!=nullptr,"organized native appearance group");
    obs_data_set_bool(settings,"show_keys",true);
    obs_data_set_int(settings,"trail_height",0);
    obs_data_set_bool(settings,"graph",false);
    obs_data_set_bool(settings,"tosu",false);
    obs_data_set_string(settings,"beatmap_artwork_mode","off");
    obs_properties_apply_settings(properties,settings);
    check(!obs_property_visible(obs_properties_get(properties,"trail_density")),"disabled trails hide detail");
    check(!obs_property_visible(obs_properties_get(properties,"graph_height")),"disabled graph hides height");
    obs_data_set_int(settings,"trail_height",100);obs_data_set_string(settings,"trail_fx","particles");
    obs_property_modified(obs_properties_get(properties,"trail_height"),settings);
    check(obs_property_visible(obs_properties_get(properties,"trail_density")),"particle details restored");
    obs_data_set_string(settings,"keys","z:Z,z:Duplicate,x:X");
    obs_data_set_string(settings,"positions","0:0,0:0");
    obs_property_modified(obs_properties_get(properties,"keys"),settings);
    auto* warning=obs_properties_get(properties,"input_warning");
    check(warning&&obs_property_visible(warning),"invalid inputs and positions visibly reported");
    auto message=std::string(obs_property_description(warning));
    check(message.find("duplicate")!=std::string::npos&&message.find("automatic")!=std::string::npos,"specific fallback explanation");
    obs_data_set_string(settings,"keys","z:Z,x:X");obs_data_set_string(settings,"positions","");
    obs_property_modified(obs_properties_get(properties,"positions"),settings);
    check(!obs_property_visible(warning),"valid configuration clears warning");
    obs_data_set_string(settings,"keys","z:Z,x:X,c:C,v:V");
    obs_data_set_string(settings,"key_colors","#ff0000,#00ffff,#ff00ff,#0000ff");
    obs_data_set_bool(settings,"preset_layout_only",true);
    obs_data_set_string(settings,"preset","taiko");
    obs_data_set_string(settings,"animation","wobble");obs_data_set_int(settings,"trail_height",23);
    check(obs_property_modified(obs_properties_get(properties,"preset"),settings),"layout-only preset");
    check(std::string(obs_data_get_string(settings,"keys"))=="z:KAT L,x:DON L,c:DON R,v:KAT R"&&std::string(obs_data_get_string(settings,"animation"))=="wobble"&&obs_data_get_int(settings,"trail_height")==23,"layout only preserves visual choices");
    check(std::string(obs_data_get_string(settings,"key_colors"))=="#ff0000ff,#00ffffff,#ff00ffff,#0000ffff","matching inputs retain explicit accents");
    obs_data_release(settings);obs_properties_destroy(properties);

    // Modify an existing source: custom geometry, distinct accents, downward trails and graph.
    settings=obs_data_create();
    obs_data_set_string(settings,"keys","z:Z,x:X");
    obs_data_set_string(settings,"positions","1:0,0:1:2");
    obs_data_set_string(settings,"key_colors","#ff0000,#00ffff");
    obs_data_set_string(settings,"trail_direction","down");
    obs_data_set_int(settings,"release_ms",350);
    obs_data_set_bool(settings,"graph",true);obs_data_set_int(settings,"graph_color",0xffff00ff);
    obs_data_set_int(settings,"graph_seconds",2);
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(150ms);
    check(obs_source_get_width(source)==240 && obs_source_get_height(source)==474,"custom geometry plus graph");
    auto custom=frame(source);
    check(custom.pixel(20,20)[3]==0,"unoccupied grid cell transparent");
    check(custom.pixel(165,210)[3]>245,"second key spans two cells");
    auto x=XKeysymToKeycode(display,XStringToKeysym("x"));
    XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,x,True,0);
    XSync(display,False);std::this_thread::sleep_for(150ms);
    custom=frame(source);
    auto red=custom.pixel(112,24),cyan=custom.pixel(165,210);
    check(red[2]>230 && red[0]<20 && red[1]<20,"per-key red");
    check(cyan[0]>230 && cyan[1]>230 && cyan[2]<20,"per-key cyan");
    XTestFakeKeyEvent(display,z,False,0);XTestFakeKeyEvent(display,x,False,0);
    XSync(display,False);std::this_thread::sleep_for(100ms);
    auto fading=frame(source);
    auto fading_red=fading.pixel(112,24);
    check(fading_red[2]>80 && fading_red[2]<250,"release fade blends pressed and idle");
    bool down_trail=false,graph_line=false;
    for(int yy=86;yy<182;++yy){auto p=fading.pixel(130,yy);if(p[2]>130 && p[3]>80)down_trail=true;}
    for(int yy=392;yy<456;++yy)for(int xx=8;xx<232;++xx){
      auto p=fading.pixel(xx,yy);if(p[0]>150 && p[2]>150 && p[1]<40 && p[3]>150)graph_line=true;
    }
    check(down_trail,"downward trail rendered below key");
    check(graph_line,"KPS graph responds to actual input above the baseline");
    std::this_thread::sleep_for(350ms);
    check(pixel(source,112,24)[2]<80,"release fade settles to idle");
    // Hide key section but retain captured graph history.
    settings=obs_data_create();obs_data_set_bool(settings,"show_keys",false);
    obs_source_update(source,settings);obs_data_release(settings);std::this_thread::sleep_for(100ms);
    check(obs_source_get_width(source)==240 && obs_source_get_height(source)==102,"standalone KPS graph");
    auto chart=frame(source);bool retained=false;
    for(int yy=20;yy<84;++yy)for(int xx=8;xx<232;++xx){
      auto p=chart.pixel(xx,yy);if(p[0]>150 && p[2]>150 && p[1]<40 && p[3]>150)retained=true;
    }
    check(retained,"style/layout update keeps rate history");
    // Reset button clears graph, including recorded peaks; no fabricated input.
    properties=obs_source_properties(source);
    obs_property_button_clicked(obs_properties_get(properties,"reset"),source);
    obs_properties_destroy(properties);std::this_thread::sleep_for(100ms);
    chart=frame(source);
    bool stale=false;
    for(int yy=20;yy<84;++yy)for(int xx=8;xx<232;++xx){
      auto p=chart.pixel(xx,yy);if(p[0]>150 && p[2]>150 && p[1]<40 && p[3]>150)stale=true;
    }
    check(!stale,"reset clears the graph");
    // An unavailable controller must not stop keyboard input in the same overlay.
    settings=obs_data_create();
    obs_data_set_string(settings,"keys","z:Z,Pad0:B0");
    obs_data_set_string(settings,"positions","");
    obs_data_set_string(settings,"key_colors","#ff0000,#00ffff");
    obs_data_set_bool(settings,"show_keys",true);obs_data_set_bool(settings,"graph",false);
    obs_data_set_int(settings,"pad_index",15);
    obs_data_set_int(settings,"release_ms",0);
    obs_source_update(source,settings);obs_data_release(settings);std::this_thread::sleep_for(150ms);
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(100ms);
    auto mixed_key=pixel(source,20,24);
    check(mixed_key[2]>230 && mixed_key[1]<20,"mixed input overlay keyboard path survives unavailable controller");
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
    // Rhythm-only view uses independent history and separate lane accents.
    settings=obs_data_create();
    obs_data_set_string(settings,"keys","z:Z,x:X");
    obs_data_set_bool(settings,"show_keys",false);obs_data_set_bool(settings,"graph",false);
    obs_data_set_bool(settings,"stats",false);obs_data_set_bool(settings,"rhythm",true);
    obs_data_set_int(settings,"rhythm_seconds",2);obs_data_set_int(settings,"rhythm_row",14);
    obs_data_set_int(settings,"reference_bpm",120);obs_data_set_int(settings,"subdivision",2);
    obs_source_update(source,settings);obs_data_release(settings);std::this_thread::sleep_for(120ms);
    check(obs_source_get_width(source)==340 && obs_source_get_height(source)==88,"rhythm-only dimensions");
    XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
    std::this_thread::sleep_for(150ms);
    XTestFakeKeyEvent(display,x,True,0);XTestFakeKeyEvent(display,x,False,0);XSync(display,False);
    std::this_thread::sleep_for(120ms);
    auto rhythm=frame(source);
    int red_x=-1,cyan_x=-1;
    for(int xx=50;xx<332;++xx){
      auto a=rhythm.pixel(xx,44),b=rhythm.pixel(xx,58);
      if(a[2]>200 && a[0]<40 && a[1]<40)red_x=xx;
      if(b[0]>200 && b[1]>200 && b[2]<40)cyan_x=xx;
    }
    check(red_x>=0 && cyan_x>red_x+8,"actual rhythm marks maintain order, spacing and lane colors");
    properties=obs_source_properties(source);
    obs_property_button_clicked(obs_properties_get(properties,"reset"),source);
    obs_properties_destroy(properties);std::this_thread::sleep_for(100ms);
    rhythm=frame(source);
    for(int xx=50;xx<332;++xx){
      auto a=rhythm.pixel(xx,44),b=rhythm.pixel(xx,58);
      check(!(a[2]>200 && a[0]<40 && a[1]<40) && !(b[0]>200 && b[1]>200 && b[2]<40),"reset removes timeline marks");
    }
    // Motion changes key geometry and still renders feedback for a subframe tap.
    settings=obs_data_create();
    obs_data_set_string(settings,"keys","z:Z");obs_data_set_string(settings,"positions","");
    obs_data_set_bool(settings,"show_keys",true);obs_data_set_bool(settings,"rhythm",false);
    obs_data_set_bool(settings,"counts",false);
    obs_data_set_int(settings,"trail_height",0);
    obs_data_set_string(settings,"animation","compress");obs_data_set_int(settings,"animation_ms",200);
    obs_source_update(source,settings);obs_data_release(settings);std::this_thread::sleep_for(120ms);
    auto neutral=frame(source);
    check(neutral.w==100 && neutral.h==90 && neutral.pixel(10,40)[3]>245,"neutral key occupies its full cell");
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(180ms);
    auto compressed=frame(source);
    check(compressed.pixel(10,40)[3]==0 && compressed.pixel(24,40)[2]>230,"compression visibly shrinks pressed key");
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(300ms);
    check(frame(source).pixels==neutral.pixels,"motion restores exact idle image");
    for(const char* animation:{"ripple","glow"}){
      settings=obs_data_create();obs_data_set_string(settings,"animation",animation);obs_data_set_int(settings,"animation_ms",500);
      obs_source_update(source,settings);obs_data_release(settings);
      properties=obs_source_properties(source);obs_property_button_clicked(obs_properties_get(properties,"reset"),source);
      obs_properties_destroy(properties);std::this_thread::sleep_for(100ms);
      neutral=frame(source);
      XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
      std::this_thread::sleep_for(100ms);
      auto pulse=frame(source);
      bool visible_pulse=false;
      for(int yy=12;yy<78;++yy)for(int xx=12;xx<88;++xx){
        auto a=pulse.pixel(xx,yy),b=neutral.pixel(xx,yy);
        if(a[2]>b[2]+30 && a[2]>a[1]+30)visible_pulse=true;
      }
      check(visible_pulse,"subframe tap renders animated accent");
      std::this_thread::sleep_for(500ms);
      check(frame(source).pixels==neutral.pixels,"pulse expires and restores exact idle image");
    }
    // Real SVG state switching and transparent custom silhouettes.
    auto set_art=[&](bool tint,bool replace,const std::string& idle_path,const std::string& pressed_path){
      auto* d=obs_data_create();auto* array=obs_data_array_create();auto* entry=obs_data_create();
      obs_data_set_string(entry,"input","Z");obs_data_set_string(entry,"idle",idle_path.c_str());
      obs_data_set_string(entry,"pressed",pressed_path.c_str());obs_data_set_bool(entry,"tint",tint);
      obs_data_set_bool(entry,"replace",replace);
      obs_data_array_push_back(array,entry);obs_data_release(entry);
      obs_data_set_array(d,"svg_art",array);obs_data_array_release(array);
      obs_data_set_string(d,"animation","none");obs_data_set_int(d,"ink",0xff00ffff);
      obs_source_update(source,d);obs_data_release(d);
      std::this_thread::sleep_for(180ms);
    };
    const std::string assets=JKPS_TEST_ASSETS;
    set_art(false,true,assets+"/idle.svg",assets+"/pressed.svg");
    auto art_idle=frame(source);
    auto ai=art_idle.pixel(50,45);
    check(ai[2]>200 && ai[1]<60 && art_idle.pixel(11,20)[3]==0,"SVG replaces keycap with transparent native artwork");
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(120ms);
    auto ap=frame(source).pixel(50,45);
    check(ap[1]>200 && ap[2]<60,"actual key event switches pressed SVG");
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(120ms);
    check(frame(source).pixels==art_idle.pixels,"release restores idle SVG");
    set_art(true,true,assets+"/idle.svg",assets+"/not-present.svg");
    ai=frame(source).pixel(50,45);
    check(ai[2]>240 && ai[1]>240 && ai[0]<10,"idle SVG receives text tint");
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(120ms);
    ap=frame(source).pixel(50,45);
    check(ap[2]>240 && ap[1]<10 && ap[0]<10,"missing pressed art reuses idle with accent tint");
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(120ms);
    set_art(false,false,assets+"/idle.svg","");
    check(frame(source).pixel(12,40)[3]>245,"icon mode retains normal keycap");
    set_art(false,true,assets+"/not-present.svg","");
    check(frame(source).pixel(12,40)[3]>245,"missing SVG falls back to normal keycap");
    // Full loopback HTTP to the native source, with a documented tosu fixture.
    jkps_test::HttpFixture server(jkps_test::example,jkps_test::artwork_png());
    settings=obs_data_create();obs_data_set_bool(settings,"show_keys",false);
    obs_data_set_bool(settings,"tosu",true);obs_data_set_int(settings,"tosu_port",server.port);
    obs_data_set_bool(settings,"tablet",true);obs_data_set_string(settings,"tablet_path","/dev/input/nonexistent-jkps");
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(800ms);
    check(obs_source_get_width(source)==340 && obs_source_get_height(source)==274,"standalone telemetry and tablet panels");
    auto telemetry_frame=frame(source);
    // Error -75 and +75 appear at opposite sides of center in the actual texture.
    auto early=telemetry_frame.pixel(92,65),late=telemetry_frame.pixel(248,65);
    check(early[0]>early[2] && early[3]>40 && late[2]>late[0] && late[3]>100,"actual game-reported signed errors in OBS texture");
    settings=obs_data_create();
    obs_data_set_bool(settings,"tosu",false);obs_data_set_bool(settings,"tablet",false);
    obs_data_set_bool(settings,"map_view",true);
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(600ms);
    auto map_only=frame(source);
    check(map_only.w==340 && map_only.h==126,"tosu map panel works without telemetry or input panels");
    check(map_only.pixel(91,33)[3]>180,"tosu native map playback cursor");
    settings=obs_data_create();obs_data_set_bool(settings,"tosu",true);
    obs_data_set_bool(settings,"tablet",true);obs_data_set_bool(settings,"map_view",false);
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(300ms);
    // Image-only presentation uses the local provider and retains no stale image.
    settings=obs_data_create();
    obs_data_set_bool(settings,"tosu",false);obs_data_set_bool(settings,"tablet",false);
    obs_data_set_string(settings,"beatmap_artwork_mode","image");
    obs_source_update(source,settings);obs_data_release(settings);
    bool image_ready=false;
    for(int i=0;i<35;++i){
      std::this_thread::sleep_for(50ms);
      auto im=frame(source);auto p=im.pixel(170,50);
      if(im.w==340&&im.h==120&&p[2]>200&&p[1]<60&&p[3]>240){image_ready=true;break;}
    }
    check(image_ready && server.art_requests==1,"native artwork renders through local HTTP, one fetch");
    settings=obs_data_create();obs_data_set_string(settings,"beatmap_artwork_mode","card");
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(250ms);
    auto card=frame(source);
    check(card.pixel(56,50)[2]>200 && card.pixel(56,50)[1]<60,"now-playing card thumbnail");
    check(server.art_requests==1,"presentation change retains same cached artwork");
    // Dynamic accent remains opt-in and never supersedes a custom per-key color.
    settings=obs_data_create();
    obs_data_set_string(settings,"beatmap_artwork_mode","off");
    obs_data_set_bool(settings,"beatmap_artwork_palette",true);
    obs_data_set_bool(settings,"beatmap_artwork_backdrop",true);
    obs_data_set_int(settings,"beatmap_artwork_strength",100);
    obs_data_set_bool(settings,"show_keys",true);obs_data_set_bool(settings,"tosu",true);
    obs_data_set_string(settings,"keys","z:Z,x:X");obs_data_set_string(settings,"positions","");
    obs_data_set_string(settings,"key_colors",",#00ffff");
    obs_data_set_int(settings,"columns",2);obs_data_set_int(settings,"key_width",84);
    obs_data_set_int(settings,"key_height",74);obs_data_set_int(settings,"trail_height",0);
    obs_data_set_int(settings,"active",0xff00ff00);
    obs_data_set_string(settings,"style","solid");obs_data_set_string(settings,"animation","none");
    auto* empty_art=obs_data_array_create();
    obs_data_set_array(settings,"svg_art",empty_art);obs_data_array_release(empty_art);
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(150ms);
    XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,x,True,0);
    XSync(display,False);std::this_thread::sleep_for(120ms);
    auto themed=frame(source);
    auto inferred=themed.pixel(20,24),explicit_accent=themed.pixel(112,24);
    check(inferred[2]>200 && inferred[1]<60 && inferred[0]>70,"artwork changes inherited pressed-key accent");
    check(explicit_accent[0]>230 && explicit_accent[1]>230 && explicit_accent[2]<20,"custom key color overrides artwork palette");
    auto backdrop=themed.pixel(2,140);
    check(backdrop[3]>30 && backdrop[2]>backdrop[1],"native telemetry background uses blurred artwork");
    XTestFakeKeyEvent(display,z,False,0);XTestFakeKeyEvent(display,x,False,0);XSync(display,False);
    check(server.art_requests==1,"artwork color and backdrop reuse the same image");
    // Full theme has distinct roles and contrast-aware labels without rewriting settings.
    settings=obs_data_create();
    obs_data_set_bool(settings,"beatmap_artwork_full_theme",true);
    obs_data_set_bool(settings,"beatmap_artwork_palette",false);
    obs_data_set_bool(settings,"beatmap_artwork_backdrop",false);
    obs_data_set_int(settings,"ink",0xffffffff);
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(150ms);
    XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,x,True,0);
    XSync(display,False);std::this_thread::sleep_for(120ms);
    auto full_theme=frame(source);
    auto explicit_theme=full_theme.pixel(112,24);
    check(explicit_theme[0]>230 && explicit_theme[1]>230 && explicit_theme[2]<20,"full theme preserves explicit cyan key");
    bool dark_label=false;
    for(int yy=24;yy<72;++yy)for(int xx=125;xx<168;++xx){
      auto p=full_theme.pixel(xx,yy);if(p[3]>240 && p[0]<35 && p[1]<35 && p[2]<35)dark_label=true;
    }
    check(dark_label,"bright key switches to dark contrast label");
    auto surface=full_theme.pixel(8,140);
    check(surface[3]>245 && surface[0]<90 && surface[1]<90 && surface[2]<90,"full theme paints opaque dark panel surface");
    auto* persisted=obs_source_get_settings(source);
    check(obs_data_get_int(persisted,"active")==0xff00ff00 && obs_data_get_int(persisted,"ink")==0xffffffff,"runtime palette does not rewrite saved colors");
    obs_data_release(persisted);
    XTestFakeKeyEvent(display,z,False,0);XTestFakeKeyEvent(display,x,False,0);XSync(display,False);
    check(server.art_requests==1,"full theme reuses existing image");
    settings=obs_data_create();obs_data_set_int(settings,"beatmap_artwork_strength",0);
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(150ms);
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(100ms);
    auto original=frame(source).pixel(20,24);
    check(original[1]>230 && original[2]<20 && original[0]<20,"zero theme strength restores original active color");
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
    settings=obs_data_create();obs_data_set_bool(settings,"beatmap_artwork_full_theme",false);
    obs_data_set_bool(settings,"beatmap_artwork_palette",true);
    obs_data_set_int(settings,"beatmap_artwork_strength",100);
    obs_source_update(source,settings);obs_data_release(settings);

    settings=obs_data_create();obs_data_set_bool(settings,"show_keys",false);
    obs_data_set_bool(settings,"beatmap_artwork_palette",false);obs_data_set_bool(settings,"beatmap_artwork_backdrop",false);
    obs_data_set_string(settings,"beatmap_artwork_mode","image");
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(150ms);
    check(frame(source).pixel(20,150)[2]>200,"artwork visible before disconnect");
    server.stop();
    std::this_thread::sleep_for(700ms);
    check(frame(source).pixel(20,150)[3]==0,"disconnected source drops cached artwork");

    settings=obs_data_create();obs_data_set_string(settings,"beatmap_artwork_mode","off");
    obs_data_set_bool(settings,"tosu",true);obs_data_set_bool(settings,"tablet",true);
    obs_source_update(source,settings);obs_data_release(settings);
    std::this_thread::sleep_for(250ms);
    auto disconnected=frame(source);
    check(disconnected.pixel(92,65)[3]==0 && disconnected.pixel(248,65)[3]==0,"disconnected telemetry clears hit-error marks");
    if(auto* port=std::getenv("JKPS_SC_TEST_PORT")){
      settings=obs_data_create();
      obs_data_set_string(settings,"telemetry_provider","sc");obs_data_set_int(settings,"sc_port",std::stoi(port));
      obs_data_set_bool(settings,"map_view",true);
      obs_source_update(source,settings);obs_data_release(settings);
      bool rendered=false;
      for(int i=0;i<30;++i){
        std::this_thread::sleep_for(50ms);
        auto f=frame(source);auto a=f.pixel(92,65),b=f.pixel(248,65);
        if(a[0]>a[2] && a[3]>40 && b[2]>b[0] && b[3]>100){
          check(f.h==400,"map panel adds source height");
          // A 25% playback cursor at x=91 and visible beat marks in the timing strip.
          check(f.pixel(91,153)[3]>180,"native map playback cursor");
          bool marks=false;for(int x=20;x<320;++x)if(f.pixel(x,202)[3]>110){marks=true;break;}
          check(marks,"native beatmap timing marks");
          rendered=true;break;
        }
      }
      check(rendered,"StreamCompanion WebSocket hit errors render in native OBS texture");
      std::this_thread::sleep_for(2200ms);
      auto f=frame(source);
      check(f.pixel(92,65)[3]==0 && f.pixel(248,65)[3]==0 && f.pixel(91,153)[3]<100,"StreamCompanion disconnect clears native texture and map cursor");
    }
    // Dedicated mode presets load editable settings via real OBS property callbacks.
    auto mode_source=obs_source_create("jkps.key-overlay","Mode preset smoke test",nullptr,nullptr);
    check(mode_source!=nullptr,"mode source creation");
    obs_source_inc_showing(mode_source);
    auto load_mode=[&](const char* name){
      auto* p=obs_source_properties(mode_source);auto* d=obs_source_get_settings(mode_source);
      obs_data_set_string(d,"preset",name);
      check(obs_property_modified(obs_properties_get(p,"preset"),d),"mode layout callback");
      check(std::string(obs_data_get_string(d,"preset"))=="custom","preset remains editable");
      obs_source_update(mode_source,d);obs_data_release(d);obs_properties_destroy(p);
      std::this_thread::sleep_for(200ms);
    };
    load_mode("taiko");
    auto* mode_settings=obs_source_get_settings(mode_source);
    check(std::string(obs_data_get_string(mode_settings,"keys"))=="z:KAT L,x:DON L,c:DON R,v:KAT R" &&
      !obs_data_get_bool(mode_settings,"rhythm_holds"),"Taiko official bindings and tap timeline");
    check(std::string(obs_data_get_string(mode_settings,"style"))=="taiko-drum","Taiko preset chooses actual split drum renderer");
    obs_data_release(mode_settings);
    auto drum_idle=frame(mode_source);
    check(drum_idle.pixel(176,146)[3]>240&&drum_idle.pixel(24,127)[3]==0,"single connected circular drum, transparent outside");
    XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,x,True,0);XSync(display,False);
    std::this_thread::sleep_for(200ms);
    auto drum=frame(mode_source);
    auto rim=drum.pixel(128,146),center=drum.pixel(154,146);
    check(rim[0]>rim[2]+70 && center[2]>center[0]+70,"Taiko native left rim blue and left face red");
    check(drum.pixel(198,146)==drum_idle.pixel(198,146)&&drum.pixel(224,146)==drum_idle.pixel(224,146),"left strikes leave both right sectors idle");
    check(drum.pixel(9,89)[3]==0,"Taiko transparent outside single drum");
    XTestFakeKeyEvent(display,z,False,0);XTestFakeKeyEvent(display,x,False,0);XSync(display,False);
    std::this_thread::sleep_for(250ms);
    auto drum_c=XKeysymToKeycode(display,XStringToKeysym("c")),drum_v=XKeysymToKeycode(display,XStringToKeysym("v"));
    XTestFakeKeyEvent(display,drum_c,True,0);XTestFakeKeyEvent(display,drum_v,True,0);XSync(display,False);
    std::this_thread::sleep_for(200ms);
    auto right=frame(mode_source);
    check(right.pixel(198,146)[2]>right.pixel(198,146)[0]+70&&right.pixel(224,146)[0]>right.pixel(224,146)[2]+70,"right face and rim respond independently");
    check(right.pixel(154,146)==drum_idle.pixel(154,146)&&right.pixel(128,146)==drum_idle.pixel(128,146),"right strikes leave left sectors idle");
    XTestFakeKeyEvent(display,drum_c,False,0);XTestFakeKeyEvent(display,drum_v,False,0);XSync(display,False);
    std::this_thread::sleep_for(250ms);
    auto* drum_settings=obs_data_create();
    obs_data_set_string(drum_settings,"hud_link",obs_source_get_uuid(mode_source));
    obs_data_set_string(drum_settings,"hud_panel","keys");
    auto* drum_hud=obs_source_create("jkps.linked-hud","Taiko drum only",drum_settings,nullptr);
    obs_data_release(drum_settings);check(drum_hud,"linked Taiko drum source");
    obs_source_inc_showing(drum_hud);std::this_thread::sleep_for(200ms);
    auto drum_rest=frame(drum_hud);
    check(drum_rest.w==352&&drum_rest.h==156&&drum_rest.pixel(176,66)[3]>240&&drum_rest.pixel(24,66)[3]==0,"keys-only HUD inherits single drum geometry without trails or stats");
    auto export_drum=[&](const Frame& f,const std::string& name){
      if(auto* folder=std::getenv("JKPS_TAIKO_PREVIEWS")){
        std::ofstream file(std::string(folder)+"/"+name+".pam",std::ios::binary);
        file<<"P7\nWIDTH "<<f.w<<"\nHEIGHT "<<f.h<<"\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n";
        for(size_t i=0;i<f.pixels.size();i+=4){
          const unsigned a=f.pixels[i+3];
          for(int j:{2,1,0})file.put(char(a?std::min(255u,(unsigned(f.pixels[i+j])*255+a/2)/a):0));
          file.put(char(a));
        }
      }
    };
    export_drum(drum_rest,"idle");
    auto make_drum_companion=[&](const char* name,bool linked){
      auto* settings=obs_data_create();obs_data_set_string(settings,"keys","z:KAT L,x:DON L,c:DON R,v:KAT R");
      obs_data_set_int(settings,"columns",4);obs_data_set_string(settings,"companion_deck","drums");
      obs_data_set_string(settings,"key_colors","#3285CE,#E34C46,#E34C46,#3285CE");
      obs_data_set_string(settings,"companion_appearance",linked?"taiko":"auto");
      if(linked)obs_data_set_string(settings,"companion_link",obs_source_get_uuid(mode_source));
      auto* companion=obs_source_create("jkps.companion",name,settings,nullptr);
      obs_data_release(settings);check(companion,"Taiko companion");obs_source_inc_showing(companion);return companion;
    };
    auto* round_cat=make_drum_companion("Linked circular Taiko",true);
    auto* pads_cat=make_drum_companion("Independent drum pads",false);
    std::this_thread::sleep_for(260ms);
    auto round_rest=frame(round_cat),pads_rest=frame(pads_cat);
    check(round_rest.w==360&&round_rest.h==320&&round_rest.pixel(180,260)[3]>240&&round_rest.pixel(24,260)[3]==0,"linked Companion round drum geometry");
    check(pads_rest.pixel(24,260)[3]>240,"original pads remain on independent Companion");
    export_drum(round_rest,"companion-idle");export_drum(pads_rest,"companion-pads");
    auto* choice=obs_data_create();obs_data_set_string(choice,"companion_appearance","taiko");
    obs_source_update(pads_cat,choice);obs_data_release(choice);std::this_thread::sleep_for(260ms);
    const auto independent_rest=frame(pads_cat);
    check(independent_rest.pixel(24,260)[3]==0&&independent_rest.pixel(180,260)[3]>240,"independent Companion switches to circular drum");
    const std::array<int,4> contact_x{135,158,202,225};

    const std::array<int,4> sector_x{128,154,198,224};
    const std::array<KeyCode,4> drum_keys{z,x,drum_c,drum_v};
    for(size_t i=0;i<4;++i){
      XTestFakeKeyEvent(display,drum_keys[i],True,0);XSync(display,False);std::this_thread::sleep_for(140ms);
      auto strike=frame(drum_hud);
      for(size_t j=0;j<4;++j){
        const auto pix=strike.pixel(sector_x[j],66),idle=drum_rest.pixel(sector_x[j],66);
        if(i==j)check((i==0||i==3)?pix[0]>pix[2]+70:pix[2]>pix[0]+70,"single Taiko strike lights its own sector");
        else check(pix==idle,"other three drum sectors stay idle");
      }
      export_drum(strike,"strike-"+std::to_string(i));
      auto cat_strike=frame(round_cat),solo_strike=frame(pads_cat);
      for(size_t j=0;j<4;++j){
        auto linked_pixel=cat_strike.pixel(contact_x[j],260),independent_pixel=solo_strike.pixel(contact_x[j],260);
        if(i==j){
          for(auto p:{linked_pixel,independent_pixel})
            check((i==0||i==3)?p[0]>p[2]+70:p[2]>p[0]+70,"linked and independent actual input strikes their drum sector");
        }else check(linked_pixel==round_rest.pixel(contact_x[j],260)&&independent_pixel==independent_rest.pixel(contact_x[j],260),"other Companion sectors idle");
      }
      export_drum(cat_strike,"companion-strike-"+std::to_string(i));

      XTestFakeKeyEvent(display,drum_keys[i],False,0);XSync(display,False);std::this_thread::sleep_for(250ms);
      check(frame(drum_hud).pixel(sector_x[i],66)==drum_rest.pixel(sector_x[i],66),"single sector returns to idle");
    }
    for(auto key:drum_keys)XTestFakeKeyEvent(display,key,True,0);
    XSync(display,False);std::this_thread::sleep_for(90ms);
    auto chord=frame(round_cat);
    for(size_t i=0;i<4;++i){auto p=chord.pixel(contact_x[i],260);check((i==0||i==3)?p[0]>p[2]+70:p[2]>p[0]+70,"linked Companion four-sector chord");}
    export_drum(chord,"companion-chord");
    for(auto key:drum_keys)XTestFakeKeyEvent(display,key,False,0);
    XSync(display,False);std::this_thread::sleep_for(260ms);
    for(auto* companion:{round_cat,pads_cat}){obs_source_dec_showing(companion);obs_source_release(companion);}
    obs_source_dec_showing(drum_hud);obs_source_release(drum_hud);
    load_mode("taiko_fj");
    mode_settings=obs_source_get_settings(mode_source);
    check(std::string(obs_data_get_string(mode_settings,"keys"))=="d:KAT L,f:DON L,j:DON R,k:KAT R","alternate Taiko keyboard bindings");
    check(std::string(obs_data_get_string(mode_settings,"style"))=="taiko-drum","alternate binding preset selects same drum");
    obs_data_release(mode_settings);
    auto* custom_drum=obs_data_create();
    obs_data_set_string(custom_drum,"positions","0:0,1:0,0:1,1:1");
    obs_source_update(mode_source,custom_drum);obs_data_release(custom_drum);std::this_thread::sleep_for(200ms);
    check(frame(mode_source).pixel(47,150)[3]>200,"custom two-row layout falls back to individual capsules");
    load_mode("catch_zx");
    mode_settings=obs_source_get_settings(mode_source);
    check(std::string(obs_data_get_string(mode_settings,"keys"))=="z:←,x:→,Shift:DASH" && obs_data_get_bool(mode_settings,"rhythm_holds"),"Catch Z/X hold layout");
    obs_data_release(mode_settings);
    load_mode("catch");
    mode_settings=obs_source_get_settings(mode_source);
    check(std::string(obs_data_get_string(mode_settings,"keys"))=="Left:←,Right:→,Shift:DASH" &&
      std::string(obs_data_get_string(mode_settings,"positions"))=="0:0,3:0,1:0:2" &&
      obs_data_get_bool(mode_settings,"rhythm_holds") && !obs_data_get_bool(mode_settings,"graph"),
      "Catch arrow layout, wide dash key and hold timeline");
    obs_data_release(mode_settings);
    auto left_key=XKeysymToKeycode(display,XStringToKeysym("Left"));
    auto shift_key=XKeysymToKeycode(display,XStringToKeysym("Shift_L"));
    XTestFakeKeyEvent(display,left_key,True,0);XTestFakeKeyEvent(display,shift_key,True,0);XSync(display,False);
    std::this_thread::sleep_for(550ms);
    auto movement=frame(mode_source);
    check(movement.w==340 && movement.h==228,"Catch compact native dimensions with ribbon area");
    auto left_hold=movement.pixel(318,166),dash_hold=movement.pixel(318,198);
    check(left_hold[0]>left_hold[2]+70 && dash_hold[2]>dash_hold[0]+70,"Catch simultaneous movement and dash durations");
    XTestFakeKeyEvent(display,left_key,False,0);XTestFakeKeyEvent(display,shift_key,False,0);XSync(display,False);
    std::this_thread::sleep_for(350ms);
    auto* no_trail=obs_data_create();obs_data_set_int(no_trail,"trail_height",0);
    obs_source_update(mode_source,no_trail);obs_data_release(no_trail);
    std::this_thread::sleep_for(80ms);
    auto past=frame(mode_source);
    auto past_hold=past.pixel(301,118);
    check(past_hold[0]>past_hold[2]+70,"released hold remains in timeline despite zero decorative trail");
    load_mode("osu");
    mode_settings=obs_source_get_settings(mode_source);
    check(!obs_data_get_bool(mode_settings,"rhythm_holds"),"switching layout restores tap timeline");
    obs_data_release(mode_settings);
    // Every catalog entry must load in OBS and map to distinct physical X11
    // keys. Exercise real input on the first and last binding of each layout.
    for(const auto& game:jkps::game_presets){
      load_mode(game.id);
      auto* d=obs_source_get_settings(mode_source);
      check(std::string(obs_data_get_string(d,"keys"))==game.keys &&
            std::string(obs_data_get_string(d,"positions"))==game.positions &&
            std::string(obs_data_get_string(d,"key_colors"))==game.colors &&
            obs_data_get_bool(d,"rhythm_holds")==game.holds &&
            std::string(obs_data_get_string(d,"trail_fx"))==game.trail_fx && std::string(obs_data_get_string(d,"animation"))==game.animation,
            "game preset applies editable layout, colors and timeline");
      obs_data_release(d);
      auto bindings=jkps::parse_bindings(game.keys);
      auto layout=jkps::make_layout(bindings.size(),game.columns,game.positions);
      auto colors=jkps::parse_colors(game.colors);
      std::vector<KeyCode> keycodes;
      std::set<KeyCode> unique;
      for(const auto& b:bindings){
        auto code=XKeysymToKeycode(display,XStringToKeysym(b.name.c_str()));
        check(code!=0 && unique.insert(code).second,"preset resolves distinct X11 controls");
        keycodes.push_back(code);
      }
      XTestFakeKeyEvent(display,keycodes.front(),True,0);
      if(keycodes.size()>1)XTestFakeKeyEvent(display,keycodes.back(),True,0);
      XSync(display,False);
      std::this_thread::sleep_for(200ms);
      auto f=frame(mode_source);
      check(f.w>=uint32_t(layout.cols*(game.width+8)+8),"catalog layout width");
      for(size_t i:{size_t(0),keycodes.size()-1}){
        auto slot=layout.slots[i];
        int x=8+slot.x*(game.width+8),y=8+slot.y*(game.height+game.trail+8)+game.trail;
        int w=slot.span*(game.width+8)-8;
        auto expected=colors[i].value();
        int matches=0;
        for(int yy=y+game.height/4;yy<y+game.height*3/4;yy+=3)
          for(int xx=x+w/4;xx<x+w*3/4;xx+=3){
            auto pixel=f.pixel(xx,yy);
            int error=std::abs(int(pixel[2])-int(expected&255))+
              std::abs(int(pixel[1])-int((expected>>8)&255))+
              std::abs(int(pixel[0])-int((expected>>16)&255));
            if(pixel[3]>240 && error<100)++matches;
          }
        if(matches<3)throw std::runtime_error(std::string("native pressed color missing for ")+game.id+" / "+bindings[i].name);
      }
      XTestFakeKeyEvent(display,keycodes.front(),False,0);
      if(keycodes.size()>1)XTestFakeKeyEvent(display,keycodes.back(),False,0);
      XSync(display,False);
      std::this_thread::sleep_for(40ms);
    }
    obs_source_dec_showing(mode_source);obs_source_release(mode_source);
    auto* fx_settings=obs_data_create();
    obs_data_set_string(fx_settings,"keys","z:Z");obs_data_set_bool(fx_settings,"stats",false);
    obs_data_set_bool(fx_settings,"counts",false);obs_data_set_int(fx_settings,"trail_height",100);
    obs_data_set_int(fx_settings,"active",0xff0088ee);obs_data_set_int(fx_settings,"idle",0xff302010);
    obs_data_set_int(fx_settings,"trail_ms",350);obs_data_set_int(fx_settings,"release_ms",0);
    auto* fx_source=obs_source_create("jkps.key-overlay","FX pack smoke test",fx_settings,nullptr);
    obs_data_release(fx_settings);check(fx_source!=nullptr,"FX source");
    obs_source_inc_showing(fx_source);
    auto fx_reset=[&]{
      auto* p=obs_source_properties(fx_source);obs_property_button_clicked(obs_properties_get(p,"reset"),fx_source);
      obs_properties_destroy(p);std::this_thread::sleep_for(70ms);
    };
    int index=0;
    for(const char* effect:{"ghost","smear","ribbon","segmented","sparks","particles","wave","glow","inertia","echo","fuzz","tremolo","note","release_rings"}){
      bool down=index++%2;
      auto* d=obs_data_create();obs_data_set_string(d,"trail_fx",effect);
      obs_data_set_string(d,"trail_direction",down?"down":"up");obs_data_set_string(d,"animation","none");
      obs_source_update(fx_source,d);obs_data_release(d);fx_reset();
      auto idle_fx=frame(fx_source);
      XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(105ms);
      XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(55ms);
      auto visible_fx=frame(fx_source);
      int pixels=0;const int top=down?82:8;
      for(int yy=top;yy<top+100;++yy)for(int xx=8;xx<92;++xx){
        auto v=visible_fx.pixel(xx,yy);
        if(v[3]>12&&v[2]>v[0]+6)++pixels;
      }
      if(pixels<5)throw std::runtime_error(std::string("trail not visible: ")+effect);
      std::this_thread::sleep_for(400ms);
      check(frame(fx_source).pixels==idle_fx.pixels,"trail expiry restores exact transparent lane");
    }
    for(const char* effect:{"pop","punch","bounce","wobble","flash","edge_pulse","lane_strobe"}){
      auto* d=obs_data_create();obs_data_set_string(d,"trail_fx","off");
      obs_data_set_string(d,"animation",effect);obs_data_set_int(d,"animation_ms",350);
      obs_source_update(fx_source,d);obs_data_release(d);fx_reset();
      auto idle_fx=frame(fx_source);
      XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
      std::this_thread::sleep_for(90ms);
      if(frame(fx_source).pixels==idle_fx.pixels)throw std::runtime_error(std::string("press FX invisible: ")+effect);
      std::this_thread::sleep_for(350ms);
      check(frame(fx_source).pixels==idle_fx.pixels,"press FX expires exactly");
    }
    auto* disabled=obs_data_create();obs_data_set_string(disabled,"trail_fx","particles");
    obs_data_set_int(disabled,"trail_strength",0);obs_data_set_int(disabled,"animation_strength",0);
    obs_source_update(fx_source,disabled);obs_data_release(disabled);fx_reset();
    auto idle_fx=frame(fx_source);
    XTestFakeKeyEvent(display,z,True,0);XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
    std::this_thread::sleep_for(100ms);
    check(frame(fx_source).pixels==idle_fx.pixels,"zero intensity disables both effect layers");
    obs_source_dec_showing(fx_source);obs_source_release(fx_source);

    // Real companion registration, independent input, linked input and lifetime.
    auto* cd=obs_data_create();
    obs_data_set_string(cd,"keys","z:Z,x:X");obs_data_set_string(cd,"key_colors","#ff0000,#00ff00");
    obs_data_set_bool(cd,"companion_labels",false);
    auto* cat=obs_source_create("jkps.companion","Companion smoke test",cd,nullptr);
    obs_data_release(cd);check(cat!=nullptr,"companion registered");
    obs_source_inc_showing(cat);std::this_thread::sleep_for(230ms);
    auto cat_frame=frame(cat);
    check(cat_frame.w==360&&cat_frame.h==320&&cat_frame.pixel(1,1)[3]==0&&cat_frame.pixel(180,100)[3]>245,"transparent native character dimensions");
    auto red_pixels=[](const Frame& f){
      int n=0;
      for(int y=int(f.h*206/320);y<int(f.h*298/320);++y)
        for(int x=int(f.w*14/360);x<int(f.w*180/360);++x){
          auto p=f.pixel(x,y);if(p[2]>150&&p[2]>p[0]+80&&p[2]>p[1]+80)++n;
        }
      return n;
    };
    check(red_pixels(cat_frame)==0,"idle controller not pressed");
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(160ms);
    auto cat_pressed=frame(cat);
    if(auto* path=std::getenv("JKPS_COMPANION_PREVIEW")){
      std::ofstream file(path,std::ios::binary);
      file<<"P6\n"<<cat_pressed.w<<" "<<cat_pressed.h<<"\n255\n";
      for(size_t i=0;i<cat_pressed.pixels.size();i+=4)
        for(int j:{2,1,0}){
          auto v=cat_pressed.pixels[i+j]+(255-cat_pressed.pixels[i+3])*32/255;
          file.put(static_cast<char>(std::min(255,int(v))));
        }
    }
    check(red_pixels(cat_pressed)>1000,"independent input lights companion key");
    check(cat_pressed.pixels!=cat_frame.pixels,"character reacts");
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(380ms);
    check(red_pixels(frame(cat))==0,"companion key releases");
    // Exercise each built-in and seeded appearance through real source updates.
    auto render_character=[&](const char* preset,const char* seed){
      auto* d=obs_data_create();obs_data_set_string(d,"character_preset",preset);
      obs_data_set_string(d,"character_seed",seed);
      obs_source_update(cat,d);obs_data_release(d);
      std::this_thread::sleep_for(120ms);
      XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(115ms);
      auto result=frame(cat);
      check(result.w==360&&result.h==320&&result.pixel(1,1)[3]==0,"character preserves transparent source size");
      check(result.pixel(180,100)[3]>245,"character renders opaque head");
      check(red_pixels(result)>1000,"character variants preserve input feedback");
      XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(45ms);
      return result;
    };
    auto export_character=[&](const Frame& result,const std::string& name){
      if(auto* folder=std::getenv("JKPS_CHARACTER_PREVIEWS")){
        std::ofstream file(std::string(folder)+"/"+name+".ppm",std::ios::binary);
        file<<"P6\n"<<result.w<<" "<<result.h<<"\n255\n";
        for(size_t i=0;i<result.pixels.size();i+=4)
          for(int j:{2,1,0}){
            auto v=result.pixels[i+j]+(255-result.pixels[i+3])*38/255;
            file.put(static_cast<char>(std::min(255,int(v))));
          }
      }
    };
    for(const auto& preset:jkps::character_presets){
      auto result=render_character(preset.id,"1");
      if(preset.species==jkps::Species::rabbit){
        int tall=0;for(int y=12;y<34;++y)for(int x=106;x<247;++x)if(result.pixel(x,y)[3]>230)++tall;
        check(tall>100,"rabbit tall ears");
      }
      if(preset.species==jkps::Species::axolotl){
        int gills=0;for(int y=55;y<130;++y)for(int x=55;x<89;++x)if(result.pixel(x,y)[3]>230)++gills;
        check(gills>80,"axolotl side gills");
      }
      if(preset.species==jkps::Species::robot){
        auto screen=result.pixel(180,92);
        check(screen[0]<100&&screen[1]<100&&screen[2]<100,"robot dark visor");
      }
      export_character(result,preset.id);
    }
    for(const char* seed:{"Sage","Neon","42"}){
      auto result=render_character("seeded",seed);
      export_character(result,std::string("seed-")+seed);
    }
    // Override colors and decorations survive reload of the source settings.
    auto* custom_character=obs_data_create();
    obs_data_set_string(custom_character,"character_preset","fox");obs_data_set_bool(custom_character,"character_override",true);
    obs_data_set_int(custom_character,"companion_coat",0xff00bbee);
    obs_data_set_string(custom_character,"character_accessory","headphones");
    obs_data_set_string(custom_character,"character_marking","stripes");
    obs_source_update(cat,custom_character);obs_data_release(custom_character);
    std::this_thread::sleep_for(140ms);
    auto persisted_character=obs_source_get_settings(cat);
    check(obs_data_get_bool(persisted_character,"character_override")&&obs_data_get_int(persisted_character,"companion_coat")==0xff00bbee &&
      std::string(obs_data_get_string(persisted_character,"character_accessory"))=="headphones","creator settings persisted");
    obs_data_release(persisted_character);
    export_character(frame(cat),"custom-fox");
    auto* recipe=obs_data_create();
    obs_data_set_string(recipe,"character_preset","workshop");
    obs_data_set_string(recipe,"character_recipe",R"({"format":"jkps-character","version":1,"name":"Native recipe","species":0,"marking":0,"accessory":0,"coat":"#ed2400","eyes":"#99aacc","accent":"#a57ac3","body":"#0000ee","ear":"inherit","paw":"inherit","tail":"inherit","belly":"#00dd00","headWidth":1,"earSize":1,"bodyWidth":1.2,"pawSize":1,"tailSize":1,"accessoryX":0,"accessoryY":0,"accessoryScale":1,"accessoryRotation":0})");
    obs_source_update(cat,recipe);obs_data_release(recipe);std::this_thread::sleep_for(200ms);
    auto custom_recipe_frame=frame(cat);
    auto head=custom_recipe_frame.pixel(180,62),belly=custom_recipe_frame.pixel(180,183);
    check(head[2]>170&&head[2]>head[1]+70,"workshop recipe head color reaches native renderer");
    check(belly[1]>120&&belly[1]>belly[2]+50,"workshop recipe belly color reaches native renderer");
    export_character(custom_recipe_frame,"workshop-recipe");
    auto* reset_character=obs_data_create();obs_data_set_string(reset_character,"character_preset","classic");
    obs_data_set_bool(reset_character,"character_override",false);obs_data_set_int(reset_character,"companion_coat",0xff39323a);
    obs_data_set_string(reset_character,"character_marking","auto");obs_data_set_string(reset_character,"character_accessory","auto");
    obs_source_update(cat,reset_character);obs_data_release(reset_character);
    std::this_thread::sleep_for(280ms);
    // Native controller gestures through observed X11 edges, not previews.
    for(const char* deck:{"drums","guitar","arcade"}){
      auto* d=obs_data_create();obs_data_set_string(d,"companion_deck",deck);
      obs_data_set_string(d,"keys",std::string_view(deck)=="guitar"?"z:STR ↑,x:STR ↓":"z:Z,x:X");
      obs_source_update(cat,d);obs_data_release(d);std::this_thread::sleep_for(280ms);
      auto idle=frame(cat);
      XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(90ms);
      auto active=frame(cat);
      check(active.pixels!=idle.pixels&&red_pixels(active)>100,"specialized deck receives physical input");
      export_character(active,std::string("deck-")+deck);
      XTestFakeKeyEvent(display,z,False,0);XSync(display,False);std::this_thread::sleep_for(300ms);
      check(red_pixels(frame(cat))<100,"specialized deck settles on release");
    }
    auto* guitar=obs_data_create();obs_data_set_string(guitar,"companion_deck","guitar");
    obs_data_set_string(guitar,"keys","a:GREEN,s:RED,j:YELLOW,k:BLUE,l:ORANGE,Up:STR ↑,Down:STR ↓,h:STAR,semicolon:WHAMMY");
    obs_data_set_int(guitar,"columns",5);
    obs_data_set_string(guitar,"positions","0:0,1:0,2:0,3:0,4:0,0:1,1:1,2:1,3:1:2");
    obs_data_set_string(guitar,"key_colors","#2A8B48,#C03A3A,#A17C19,#3272C4,#B65D26,#68798E,#68798E,#7758B8,#7758B8");
    obs_source_update(cat,guitar);obs_data_release(guitar);std::this_thread::sleep_for(280ms);
    auto guitar_idle=frame(cat);
    check(guitar_idle.pixel(22,251)[3]>230&&guitar_idle.pixel(22,290)[3]==0,"native guitar neck instead of rectangular deck");
    auto fret_key=XKeysymToKeycode(display,XStringToKeysym("a"));
    auto strum_key=XKeysymToKeycode(display,XStringToKeysym("Up"));
    XTestFakeKeyEvent(display,fret_key,True,0);XTestFakeKeyEvent(display,strum_key,True,0);XSync(display,False);
    std::this_thread::sleep_for(90ms);
    auto guitar_live=frame(cat);
    check(guitar_live.pixel(42,256)!=guitar_idle.pixel(42,256),"native guitar fret responds to observed press");
    export_character(guitar_live,"guitar-prop");
    XTestFakeKeyEvent(display,fret_key,False,0);XTestFakeKeyEvent(display,strum_key,False,0);XSync(display,False);
    std::this_thread::sleep_for(300ms);
    for(bool scratch:{false,true}){
      auto* rotary=obs_data_create();obs_data_set_string(rotary,"companion_deck","arcade");
      obs_data_set_string(rotary,"keys",scratch?"z:SCR−,x:SCR+,a:1,s:2,d:3,f:4,j:5,k:6,l:7":"z:VOL L−,x:VOL L+,a:VOL R−,s:VOL R+,d:BT A,f:BT B,j:BT C,k:BT D,c:FX L,m:FX R");
      obs_data_set_int(rotary,"columns",scratch?8:4);
      obs_data_set_string(rotary,"positions",scratch?"0:0,0:1,1:1,2:0,3:1,4:0,5:1,6:0,7:1":"0:0,1:0,2:0,3:0,0:1,1:1,2:1,3:1,0:2:2,2:2:2");
      obs_source_update(cat,rotary);obs_data_release(rotary);std::this_thread::sleep_for(280ms);
      auto idle=frame(cat);
      XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(90ms);
      auto spinning=frame(cat);std::this_thread::sleep_for(200ms);
      auto later=frame(cat);
      auto changed=[&](const Frame& a,const Frame& b){
        int n=0;for(int y=210;y<(scratch?295:234);++y)for(int x=16;x<(scratch?55:175);++x)if(a.pixel(x,y)!=b.pixel(x,y))++n;
        return n;
      };
      check(changed(idle,spinning)>15&&changed(spinning,later)>10,"native rotary geometry moves with held captured direction");
      export_character(later,scratch?"scratch-prop":"rotary-prop");
      XTestFakeKeyEvent(display,x,True,0);XSync(display,False);std::this_thread::sleep_for(90ms);
      auto opposed=frame(cat);check(changed(later,opposed)>10,"opposing captured directions cancel rotation");
      XTestFakeKeyEvent(display,z,False,0);XTestFakeKeyEvent(display,x,False,0);XSync(display,False);
      std::this_thread::sleep_for(300ms);
      auto compact=frame(cat);
      auto* presentation=obs_data_create();obs_data_set_string(presentation,"companion_appearance","expanded");
      obs_data_set_string(presentation,"companion_finish","pearl");obs_source_update(cat,presentation);obs_data_release(presentation);
      std::this_thread::sleep_for(180ms);
      auto large=frame(cat);check(large.pixel(180,204)!=compact.pixel(180,204),"native finish changes controller shell");
      XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(120ms);
      auto live=frame(cat);check(live.pixels!=large.pixels,"expanded controller responds to existing binding");
      export_character(live,scratch?"scratch-expanded":"rotary-expanded");
      XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
      presentation=obs_data_create();obs_data_set_string(presentation,"companion_appearance","auto");
      obs_data_set_string(presentation,"companion_finish","classic");obs_source_update(cat,presentation);obs_data_release(presentation);
      std::this_thread::sleep_for(300ms);
    }
    auto* restore_deck=obs_data_create();obs_data_set_string(restore_deck,"companion_deck","keys");
    obs_data_set_string(restore_deck,"keys","z:Z,x:X");obs_data_set_string(restore_deck,"positions","");obs_data_set_string(restore_deck,"key_colors","#ff0000,#00ff00");obs_data_set_int(restore_deck,"columns",2);obs_source_update(cat,restore_deck);obs_data_release(restore_deck);
    auto* cat_props=obs_source_properties(cat);
    auto* cat_preset=obs_data_create();obs_data_set_string(cat_preset,"preset","taiko");
    check(obs_property_modified(obs_properties_get(cat_props,"preset"),cat_preset)&&
      std::string(obs_data_get_string(cat_preset,"companion_deck"))=="drums","Taiko preset selects drum controller");
    obs_data_set_string(cat_preset,"preset","clone_hero");
    check(obs_property_modified(obs_properties_get(cat_props,"preset"),cat_preset)&&
      std::string(obs_data_get_string(cat_preset,"companion_deck"))=="guitar","Clone Hero preset selects guitar controller");
    obs_data_set_string(cat_preset,"companion_link","example-linked-source");
    obs_data_set_string(cat_preset,"character_preset","fox");
    obs_properties_apply_settings(cat_props,cat_preset);
    check(!obs_property_visible(obs_properties_get(cat_props,"independent_group")),"linked companion hides independent setup");
    check(!obs_property_visible(obs_properties_get(cat_props,"character_seed")),"named character hides seed");
    check(!obs_property_visible(obs_properties_get(cat_props,"companion_coat")),"preset colors hide override picker");
    obs_data_set_string(cat_preset,"companion_link","");
    obs_data_set_string(cat_preset,"character_preset","seeded");
    obs_data_set_bool(cat_preset,"character_override",true);
    obs_property_modified(obs_properties_get(cat_props,"companion_link"),cat_preset);
    check(obs_property_visible(obs_properties_get(cat_props,"independent_group"))&&
          obs_property_visible(obs_properties_get(cat_props,"character_seed"))&&
          obs_property_visible(obs_properties_get(cat_props,"companion_coat")),"independent and seeded controls restored");
    obs_data_release(cat_preset);obs_properties_destroy(cat_props);
    auto* fd=obs_data_create();
    obs_data_set_string(fd,"keys","z:Z,x:X");obs_data_set_string(fd,"key_colors","#ff0000,#00ff00");
    obs_data_set_bool(fd,"stats",false);obs_data_set_int(fd,"trail_height",0);
    auto* feed_source=obs_source_create("jkps.key-overlay","Companion linked overlay",fd,nullptr);
    obs_data_release(fd);check(feed_source!=nullptr,"linked source");
    const std::string uuid=obs_source_get_uuid(feed_source);
    check(!uuid.empty(),"stable source UUID");
    obs_source_inc_showing(feed_source);
    auto* cp=obs_source_properties(cat);
    auto* link_prop=obs_properties_get(cp,"companion_link");
    bool listed=false;
    for(size_t i=0;i<obs_property_list_item_count(link_prop);++i)
      if(uuid==obs_property_list_item_string(link_prop,i))listed=true;
    check(listed,"link picker discovers regular overlay");
    obs_properties_destroy(cp);
    cd=obs_data_create();obs_data_set_string(cd,"companion_link",uuid.c_str());
    obs_data_set_string(cd,"keys","c:C");obs_data_set_int(cd,"companion_scale",75);
    obs_source_update(cat,cd);obs_data_release(cd);
    std::this_thread::sleep_for(230ms);
    check(frame(cat).w==270&&frame(cat).h==240,"companion scales raster");
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(170ms);
    check(red_pixels(frame(cat))>500,"linked input mirrors actual overlay color despite different independent binding");
    auto* parent_before=obs_source_get_settings(feed_source);
    const std::string parent_json=obs_data_get_json(parent_before);obs_data_release(parent_before);
    auto* finish_patch=obs_data_create();obs_data_set_string(finish_patch,"companion_finish","pearl");
    obs_source_update(cat,finish_patch);obs_data_release(finish_patch);std::this_thread::sleep_for(150ms);
    auto linked_pearl=frame(cat);auto shell=linked_pearl.pixel(135,153);
    check(shell[0]>150&&shell[1]>150&&shell[2]>150&&red_pixels(linked_pearl)>500,"linked finish changes shell without losing held parent input");
    auto* parent_after=obs_source_get_settings(feed_source);
    check(parent_json==obs_data_get_json(parent_after),"child presentation does not mutate parent settings");obs_data_release(parent_after);
    finish_patch=obs_data_create();obs_data_set_string(finish_patch,"companion_finish","classic");obs_source_update(cat,finish_patch);obs_data_release(finish_patch);
    obs_source_set_name(feed_source,"Renamed linked overlay");
    std::this_thread::sleep_for(140ms);
    check(red_pixels(frame(cat))>500,"UUID link survives rename");
    obs_source_dec_showing(feed_source);std::this_thread::sleep_for(220ms);
    check(red_pixels(frame(cat))==0,"hidden overlay invalidates companion feed");
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
    auto c_key=XKeysymToKeycode(display,XStringToKeysym("c"));
    XTestFakeKeyEvent(display,c_key,True,0);XSync(display,False);std::this_thread::sleep_for(160ms);
    auto no_fallback=frame(cat);
    // The deck has no keycaps while the linked source is hidden; it must not fall back to independent capture.
    auto empty_deck=no_fallback.pixel(40,205);
    check(empty_deck[0]<90&&empty_deck[1]<90&&empty_deck[2]<90,"missing feed does not show independent key");
    XTestFakeKeyEvent(display,c_key,False,0);XSync(display,False);
    obs_source_inc_showing(feed_source);std::this_thread::sleep_for(180ms);
    XTestFakeKeyEvent(display,z,True,0);XSync(display,False);std::this_thread::sleep_for(160ms);
    check(red_pixels(frame(cat))>500,"feed recovers after showing");
    XTestFakeKeyEvent(display,z,False,0);XSync(display,False);
    obs_source_dec_showing(feed_source);obs_source_release(feed_source);
    std::this_thread::sleep_for(200ms);
    check(red_pixels(frame(cat))==0,"deleted linked source invalidates feed");
    obs_source_dec_showing(cat);obs_source_release(cat);
    XCloseDisplay(display);
    obs_source_dec_showing(source);obs_source_release(source);obs_shutdown();
    std::cout<<"OBS native properties, transparency, X11 edges, layout, accents, fades, trails, graphs, rhythm, motion, SVG and reset PASS\n";
    return 0;
  }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
