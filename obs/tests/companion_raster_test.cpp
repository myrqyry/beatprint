#include "companion_raster.hpp"
#include "draw_helpers.hpp"
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace jkps;
using namespace std::chrono_literals;
void check(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
RasterFrame wait_frame(CompanionRasterWorker& worker){
  for(int i=0;i<500;++i){if(auto result=worker.take())return std::move(*result);std::this_thread::sleep_for(2ms);}
  throw std::runtime_error("worker did not produce a frame");
}
int main(){
  CompanionRasterWorker worker;
  CompanionRasterJob job;
  job.width=360;job.height=320;job.now=500;job.since=0;
  job.input.layout=make_layout(4,4,"");job.input.lanes={{"D",0xffcc7766,true,480},{"F"},{"J"},{"K"}};
  job.character=make_character("fox","",false,0,0,"auto","auto");
  job.background=0x70443322;
  check(worker.submit(job),"submit frame");
  auto first=wait_frame(worker);
  check(!first.failed&&first.width==360&&first.height==320,"frame dimensions");
  check(first.deck_hits>0&&first.deck_builds==1,"worker uses static keycap cache");
  auto* surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,360,320);
  auto* c=cairo_create(surface);
  cairo_set_operator(c,CAIRO_OPERATOR_SOURCE);rgba(c,job.background);cairo_paint(c);cairo_set_operator(c,CAIRO_OPERATOR_OVER);
  render_companion(c,job.character,job.input,job.now,job.since,job.labels,job.sleep,job.font,job.width,job.height,job.unavailable);
  cairo_destroy(c);cairo_surface_flush(surface);
  check(first.pixels.size()==360*320*4&&!std::memcmp(first.pixels.data(),cairo_image_surface_get_data(surface),first.pixels.size()),"worker and synchronous pixels identical");
  cairo_surface_destroy(surface);
  // Exercise actual Cairo output buffers, not just the mailbox fixture.
  const auto* allocation=first.pixels.data();
  worker.recycle(std::move(first));
  for(int i=0;i<60;++i){
    job.now=501+i;check(worker.submit(job),"stable-size raster");
    auto frame=wait_frame(worker);
    check(!frame.failed&&frame.model_time==job.now&&frame.pixels.size()==360*320*4,"complete current frame");
    check(frame.pixels.data()==allocation,"same output allocation after warmup");
    worker.recycle(std::move(frame));
  }
  // The real worker and synchronous renderer must agree for each tablet pose.
  job.input.aim.hand=AimHand::Right;
  job.input.pointer={true,true,true,.2,.8,.7,560};
  job.now=580;
  auto parity=[&]{
    check(worker.submit(job),"submit aiming frame");auto frame=wait_frame(worker);
    auto* s=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,job.width,job.height);
    auto* ctx=cairo_create(s);
    cairo_set_operator(ctx,CAIRO_OPERATOR_SOURCE);rgba(ctx,job.background);cairo_paint(ctx);
    cairo_set_operator(ctx,CAIRO_OPERATOR_OVER);
    render_companion(ctx,job.character,job.input,job.now,job.since,job.labels,job.sleep,job.font,job.width,job.height,job.unavailable);
    cairo_destroy(ctx);cairo_surface_flush(s);
    check(!frame.failed&&frame.pixels.size()==size_t(job.width*job.height*4)&&
          !std::memcmp(frame.pixels.data(),cairo_image_surface_get_data(s),frame.pixels.size()),"aiming pixel parity");
    cairo_surface_destroy(s);return frame;
  };
  auto aim1=parity();
  job.input.pointer.x=.8;job.input.pointer.y=.2;
  auto aim2=parity();check(aim1.pixels!=aim2.pixels,"pointer movement changes raster");
  job.input.aim.hand=AimHand::Left;job.input.aim.rotation=270;
  auto aim3=parity();check(aim2.pixels!=aim3.pixels,"hand/rotation changes raster");
  job.input.pointer.present=false;
  auto aim4=parity();check(aim3.pixels!=aim4.pixels,"proximity exit changes raster");
  job.input.aim.device=AimDevice::Mouse;
  job.input.pointer={true,true,true,.25,.75,1.,580};
  auto mouse=parity();check(mouse.pixels!=aim4.pixels,"mouse pose rendered");
  job.input.aim={};job.input.pointer={};
  job.input.fingers=true;job.input.expression=100;
  job.input.finger_map=parse_finger_map("L1,L2,R1,R2");
  job.input.lanes[1].down=true;job.input.lanes[1].pressed=job.now;
  job.input.lanes[2].down=true;job.input.lanes[2].pressed=job.now;
  auto detailed=parity();
  job.input.fingers=false;auto normal=parity();
  check(detailed.pixels!=normal.pixels,"individual fingers change raster");
  job.input.expression=0;auto neutral=parity();
  check(normal.pixels!=neutral.pixels,"expression strength changes raster");
  job.input.finger_map.clear();
  for(auto kind:{ReactionKind::milestone,ReactionKind::miss,ReactionKind::slider_break,ReactionKind::rest,ReactionKind::results}){
    job.input.reaction={kind,560,1580,100};
    auto reacted=parity();check(reacted.pixels!=neutral.pixels,"reaction changes actual pixels");
  }
  job.input.reaction={};
  auto saved_in=job.input;auto saved_now=job.now;
  job.input={};job.input.layout=make_layout(4,4,"");
  job.input.lanes={{"KA",0xffdca174,true,1000},{"DON",0xff7869e3,true,1000},{"DON",0xff7869e3,true,1000},{"KA",0xffdca174,false,-1}};
  job.input.deck="drums";job.now=1020;
  auto strike=parity();job.now=1250;auto raised=parity();
  check(strike.pixels!=raised.pixels,"drum stick motion decays even on held inputs");
  job.input.deck="arcade";job.now=1020;auto arcade=parity();
  job.input.deck="keys";auto ordinary=parity();
  check(arcade.pixels!=ordinary.pixels&&strike.pixels!=arcade.pixels,"distinct controller raster treatments");
  job.input.deck="guitar";job.input.layout=make_layout(4,4,"");
  job.input.lanes={{"STR ↑",0xff00ccff,true,1000},{"STR ↓",0xff00ccff,false,-1},{"GREEN",0xff00ff00,true,1000},{"ORANGE",0xff00aaff,true,1000}};
  auto strum_up=parity();
  job.input.lanes[0].down=false;job.input.lanes[0].pressed=-1;
  job.input.lanes[1].down=true;job.input.lanes[1].pressed=1000;
  auto strum_down=parity();check(strum_up.pixels!=strum_down.pixels,"directional strum reaches raster");
  job.input={};job.input.deck="guitar";
  job.input.layout=make_layout(9,5,"0:0,1:0,2:0,3:0,4:0,0:1,1:1,2:1,3:1:2");
  for(auto* label:{"GREEN","RED","YELLOW","BLUE","ORANGE","STR ↑","STR ↓","STAR","WHAMMY"})job.input.lanes.push_back({label});
  job.input.lanes[0].down=true;job.input.lanes[0].pressed=1000;
  job.input.lanes[5].down=true;job.input.lanes[5].pressed=1000;
  auto full_guitar=parity();
  job.input.layout=make_layout(9,5,"");auto compact_guitar=parity();
  check(full_guitar.pixels!=compact_guitar.pixels,"canonical instrument geometry and custom fallback rendered");
  job.input={};job.input.deck="arcade";job.input.layout=make_layout(4,4,"");
  job.input.lanes={{"VOL L−",0xff00ccff,true,1000},{"VOL L+",0xff00ccff,false,-1},{"VOL R−",0xffcc00ff,false,-1},{"VOL R+",0xffcc00ff,true,1000}};
  job.now=1100;auto rotating=parity();job.now=1300;auto advanced=parity();
  check(rotating.pixels!=advanced.pixels,"held rotary controls animate over time");
  job.input.lanes[0].down=false;job.input.lanes[3].down=false;auto stopped=parity();
  check(stopped.pixels!=advanced.pixels,"released rotary returns to neutral");
  job.input.lanes={{"SCR−",0xff00ccff,true,1000},{"SCR+",0xff00ccff,false,-1}};
  job.input.layout=make_layout(2,1,"");job.now=1100;auto platter=parity();
  job.input.lanes[0].down=false;job.input.lanes[0].pressed=-1;job.input.lanes[1].down=true;job.input.lanes[1].pressed=1000;
  check(platter.pixels!=parity().pixels,"scratch direction changes raster");
  job.input={};job.input.deck="arcade";
  job.input.layout=make_layout(10,4,"0:0,1:0,2:0,3:0,0:1,1:1,2:1,3:1,0:2:2,2:2:2");
  for(auto* label:{"VOL L−","VOL L+","VOL R−","VOL R+","BT A","BT B","BT C","BT D","FX L","FX R"})job.input.lanes.push_back({label});
  job.input.lanes[0].down=true;job.input.lanes[0].pressed=1000;
  auto automatic=parity();job.input.appearance=ControllerAppearance::expanded;
  auto expanded=parity();check(expanded.pixels!=automatic.pixels,"expanded geometry changes controller raster");
  job.input.finish=ControllerFinish::pearl;auto pearl=parity();
  job.input.finish=ControllerFinish::neon;auto neon=parity();
  check(pearl.pixels!=expanded.pixels&&neon.pixels!=pearl.pixels,"distinct finishes reach actual raster");
  job.input.appearance=ControllerAppearance::grid;check(parity().pixels!=neon.pixels,"grid geometry overrides paired prop");
  job.input.finish=ControllerFinish::classic;
  job.input.appearance=ControllerAppearance::automatic;
  check(parity().pixels==automatic.pixels,"restoring original presentation preserves pixels");
  job.input={};job.input.deck="arcade";job.input.layout=make_layout(2,2,"");
  job.input.lanes={{"VOL L−",0xff00ccff},{"VOL L+",0xff00ccff}};
  job.input.analog=true;job.input.axes[0]={0,-1,8192};job.input.axes[1]={0,1,8192};
  job.now=1100;auto deflected=parity();
  job.input.axes[0].raw=job.input.axes[1].raw=-8192;
  check(parity().pixels!=deflected.pixels,"actual signed subthreshold axis position reaches rotary raster");
  job.input.axes={};auto unavailable=parity();
  job.input.analog=false;check(parity().pixels==unavailable.pixels,"unavailable analog retains digital presentation");
  job.input.deck="keys";job.input.lanes={{"Left",0xff00ccff},{"Right",0xff00ccff}};
  job.input.analog=true;job.input.axes[0]={0,-1,0};job.input.axes[1]={0,1,0};
  auto neutral_bar=parity();job.input.axes[0].raw=job.input.axes[1].raw=8192;
  auto magnitude_bar=parity();
  check(neutral_bar.pixels!=magnitude_bar.pixels,"subthreshold axis magnitude changes settled keycap bar");
  job.input.analog=false;auto no_bar=parity();
  check(no_bar.pixels!=magnitude_bar.pixels,"opt-out removes axis indicator");
  job.input={};job.input.deck="arcade";job.input.layout=make_layout(2,2,"");
  job.input.lanes={{"SCR−",0xff00ccff},{"SCR+",0xff00ccff}};
  job.input.relative_enabled=true;job.input.counts_per_turn[0]=100;
  job.input.relative[0].valid=true;job.input.relative[0].net=25;
  job.input.relative[0].delta=25;job.input.relative[0].at=1100;
  job.now=1110;auto relative_positive=parity();
  job.input.relative[0].net=-25;job.input.relative[0].delta=-50;
  check(parity().pixels!=relative_positive.pixels,"signed relative input changes platter and paw raster");
  job.now=1400;auto relative_idle=parity();
  job.input.relative_enabled=false;check(parity().pixels!=relative_idle.pixels,"relative orientation persists after movement expires");
  job.input={};job.input.deck="drums";job.input.layout=make_layout(4,4,"");
  job.input.lanes={{"KAT L",0xffce8532},{"DON L",0xff464ce3},{"DON R",0xff464ce3},{"KAT R",0xffce8532}};
  job.now=1000;auto separate=parity();
  job.input.appearance=ControllerAppearance::taiko;
  auto drum_idle=parity();check(drum_idle.pixels!=separate.pixels,"circular drum distinct from existing pads");
  auto sector=[](const RasterFrame& f,size_t i){
    const int x[]={135,158,202,225};const auto* p=f.pixels.data()+(260*f.width+x[i])*4;
    return std::array<uint8_t,4>{p[0],p[1],p[2],p[3]};
  };
  for(size_t i=0;i<4;++i){
    job.input.lanes[i].down=true;job.input.lanes[i].pressed=1000;auto drum_hit=parity();
    for(size_t j=0;j<4;++j){
      auto v=sector(drum_hit,j);
      if(j==i)check(taiko_rim(i)?v[0]>v[2]+70:v[2]>v[0]+70,"circular instrument sector color");
      else check(v==sector(drum_idle,j),"other drum sectors unchanged");
    }
    job.now=1200;auto lifted=parity();
    check(lifted.pixels!=drum_hit.pixels&&sector(lifted,i)==sector(drum_hit,i),"stick recovers during hold without losing highlight");
    job.input.lanes[i].down=false;job.input.lanes[i].pressed=-1;job.now=1000;
  }
  for(auto& lane:job.input.lanes){lane.down=true;lane.pressed=1000;}
  auto drum_chord=parity();
  for(size_t i=0;i<4;++i){auto v=sector(drum_chord,i);check(taiko_rim(i)?v[0]>v[2]+70:v[2]>v[0]+70,"all four sectors can light simultaneously");}
  for(auto& lane:job.input.lanes){lane.down=false;lane.pressed=-1;}
  job.input.lanes[0].pressed=1000;job.input.lanes[1].pressed=1060;
  job.now=1060;auto roll_contact=parity();
  job.now=1120;auto roll_recovered=parity();
  check(roll_contact.pixels!=roll_recovered.pixels&&sector(roll_recovered,1)==sector(drum_idle,1),"rapid roll expires at observed interval");
  job.input.lanes[1].down=true;job.input.lanes[1].strike_observed=false;
  job.input.lanes[0].pressed=-1;job.now=1060;auto seeded=parity();
  check(sector(seeded,1)[2]>sector(seeded,1)[0]+70,"seeded hold still highlights face");
  job.input.lanes[1].pressed=-1;
  check(parity().pixels==seeded.pixels,"seeded hold has no timestamp-driven strike");
  job.input.lanes[1].down=false;job.input.lanes[1].strike_observed=true;job.now=1000;
  job.input.appearance=ControllerAppearance::automatic;
  check(parity().pixels==separate.pixels,"restoring separate drum pads preserves prior rendering");
  job.input=saved_in;job.now=saved_now;
  // Custom recipe paw tint must reach the refined robot palm, not just its arm.
  auto previous_character=job.character;
  auto previous_input=job.input;
  job.character=make_character("robot","",false,0,0,"auto","auto");
  job.character.paw=0xff00ee11;
  job.input.lanes.clear();job.input.fingers=false;
  auto custom_robot=parity();
  unsigned tinted=0;
  for(int y=190;y<202;++y)for(int x=124;x<146;++x){
    auto palm=size_t((y*job.width+x)*4);
    if(custom_robot.pixels[palm+1]>160&&custom_robot.pixels[palm+1]>custom_robot.pixels[palm+2]+60)++tinted;
  }
  check(tinted>80,"custom robot palm retains tint");
  // Exercise every species with the same real synchronous/worker renderer.
  for(const auto& preset:character_presets){
    job.character=make_character(preset.id,"",false,preset.coat,preset.eyes,"auto","auto");
    job.input={};job.input.layout=make_layout(4,4,"");
    job.input.lanes={{"D"},{"F"},{"J"},{"K"}};
    job.now=1000;auto idle1=parity();
    job.now=1700;auto idle2=parity();
    check(idle1.pixels!=idle2.pixels,"species idle motion changes pixels");
    job.now=1000;job.input.reaction={ReactionKind::milestone,900,2400,100};
    auto smile=parity();
    job.input.reaction={ReactionKind::miss,900,1900,0};
    auto surprise=parity();
    check(smile.pixels!=surprise.pixels&&idle1.pixels!=smile.pixels,"species reaction expression renders");
    job.input.reaction={};job.now=14000;auto sleep1=parity();
    job.now=14700;auto sleep2=parity();
    check(sleep1.pixels!=sleep2.pixels,"species sleeping motion changes pixels");
  }
  job.now=580;
  job.character=previous_character;job.input=previous_input;

  // Exercise the actual cached pixels over nonopaque backgrounds and
  // dynamic characters, not just cache key or hit counts.
  CompanionDeckCache deck_cache;
  auto render_deck=[&](CompanionDeckCache* cache){
    auto* surf=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,job.width,job.height);
    auto* ctx=cairo_create(surf);
    cairo_set_operator(ctx,CAIRO_OPERATOR_SOURCE);rgba(ctx,job.background);cairo_paint(ctx);
    cairo_set_operator(ctx,CAIRO_OPERATOR_OVER);
    render_companion(ctx,job.character,job.input,job.now,job.since,job.labels,job.sleep,job.font,job.width,job.height,job.unavailable,cache);
    cairo_destroy(ctx);cairo_surface_flush(surf);
    auto* pixels=cairo_image_surface_get_data(surf);
    std::vector<uint8_t> result(pixels,pixels+job.width*job.height*4);
    cairo_surface_destroy(surf);return result;
  };
  auto verify_deck=[&]{check(render_deck(&deck_cache)==render_deck(nullptr),"cached deck pixel parity");};
  job.input={};job.input.layout=make_layout(4,4,"");job.input.lanes={{"D"},{"F"},{"J"},{"K"}};
  job.now=1000;verify_deck();job.now=1300;verify_deck();
  check(deck_cache.hits()>0&&deck_cache.builds()==1,"static deck reuse");
  job.input.lanes[1].down=true;job.input.lanes[1].pressed=job.now;verify_deck();
  check(deck_cache.builds()==1,"held lane bypasses cache without retiring stationary tiles");
  job.input.lanes[1].down=false;job.now+=100;verify_deck();
  job.now+=300;verify_deck();
  job.input.lanes[0].label="Space";verify_deck();check(deck_cache.builds()==2,"label invalidates cache");
  job.input.deck="drums";verify_deck();
  job.input.deck="arcade";verify_deck();
  job.input.aim.hand=AimHand::Right;job.input.pointer={true,true,true,.7,.2,.6,job.now};verify_deck();
  job.input.deck="guitar";verify_deck();
  job.input.aim={};job.input.deck="keys";job.width=540;job.height=480;verify_deck();
  job.width=180;job.height=160;verify_deck();
  job.width=450;job.height=400;verify_deck();
  job.labels=false;verify_deck();job.labels=true;verify_deck();
  job.font="Serif";verify_deck();job.font="Sans";verify_deck();
  job.input.lanes[0].color=0xff00ff00;verify_deck();
  job.input.layout=make_layout(4,4,"0:0:2,3:0,1:1,3:2");verify_deck();
  // Explicit bypass in the actual worker still matches the direct painter.
  job.cache_deck=false;auto bypassed=parity();
  check(bypassed.deck_hits==0&&bypassed.deck_builds==0,"worker cache bypass");
  job.cache_deck=true;
  job.width=720;job.height=640;job.input.layout=make_layout(32,16,"");job.input.lanes.resize(32);verify_deck();
  if(std::getenv("JKPS_BENCH_DECK")){
    using Clock=std::chrono::steady_clock;
    for(int count:{2,4,16,32}){
      job.width=360;job.height=320;job.input.layout=make_layout(count,std::min(count,8),"");
      job.input.lanes.assign(count,{"Key",0xffcc7766,false,-1});
      auto* surf=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,job.width,job.height);
      enable_text_cache(surf);
      CompanionDeckCache cache;
      auto draw=[&](bool cached,int i){
        auto* ctx=cairo_create(surf);
        cairo_set_operator(ctx,CAIRO_OPERATOR_SOURCE);rgba(ctx,job.background);cairo_paint(ctx);
        cairo_set_operator(ctx,CAIRO_OPERATOR_OVER);
        job.input.lanes[0].down=i%3==0;job.input.lanes[0].pressed=job.input.lanes[0].down?1000+i*17:-1;
        render_companion(ctx,job.character,job.input,1000+i*17,0,true,true,"Sans",job.width,job.height,false,cached?&cache:nullptr);
        cairo_destroy(ctx);cairo_surface_flush(surf);
      };
      for(int i=0;i<30;++i){draw(false,i);draw(true,i);}
      RenderSamples direct,layer;
      for(int i=0;i<400;++i){
        for(bool cached:{i%2==0,i%2!=0}){
          auto start=Clock::now();draw(cached,i);
          (cached?layer:direct).add(std::chrono::duration<double,std::micro>(Clock::now()-start).count());
        }
      }
      std::cout<<"DECK_BENCH lanes="<<count<<" direct_p50_us="<<direct.summary().p50
        <<" cached_p50_us="<<layer.summary().p50<<" direct_p95_us="<<direct.summary().p95
        <<" cached_p95_us="<<layer.summary().p95<<" hits="<<cache.hits()<<" builds="<<cache.builds()<<std::endl;
      cairo_surface_destroy(surf);
    }
  }
  job.width=360;job.height=320;job.character=previous_character;job.input=previous_input;job.now=580;

  // Queue replacement and retirement: a burst cannot grow pending jobs.
  for(int i=0;i<300;++i){job.now=600+i;check(worker.submit(job),"replace pending");}
  worker.invalidate();
  check(!worker.take(),"retired completed frame cannot be consumed");
  job.width=720;job.height=640;job.now=1200;job.character.species=Species::robot;
  check(worker.submit(job),"new generation resize");
  auto resized=wait_frame(worker);
  check(!resized.failed&&resized.width==720&&resized.height==640&&resized.model_time==1200,"only current generation resize arrives");
  job.width=721;check(!worker.submit(job),"reject oversized dimensions");
  job.width=360;job.height=320;
  for(int i=0;i<60;++i){job.now=1300+i;check(worker.submit(job),"bounded queue");}
  worker.shutdown();
  check(!worker.take()&&!worker.submit(job),"shutdown discards queued output and rejects submissions");
  std::cout<<"Companion raster worker pixel parity, replacement, resize, retirement and shutdown PASS\n";
}
