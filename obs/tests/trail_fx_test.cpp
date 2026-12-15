#include "trail_fx.hpp"
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){
  auto span=trail_span({1000,1200},1300,600,120);
  check(span && span->near==20 && span->far==60,"release interval maps to exact trail distance");
  auto hold=trail_span({1000,-1},2000,600,120);
  check(hold && hold->near==0 && hold->far==120,"held trail saturates at height");
  check(!trail_span({1000,1200},1900,600,120),"expired interval");
  check(!trail_span({1000,-1},900,600,120),"future edge not shown");
  check(!trail_span({1000,-1},1100,600,0),"disabled geometry");
  auto tap=trail_span({1000,1000},1000,600,120);
  check(tap && tap->far>=2,"subframe taps visible");
  for(int i=0;i<8;++i){
    auto a=trail_particle(1234,2,i,.4),b=trail_particle(1234,2,i,.4);
    check(a==b && a.x>=0 && a.x<=1 && a.distance>=0 && a.distance<=1 && a.alpha>0 && a.alpha<=1,"bounded deterministic particle");
    check(trail_particle(1234,2,i,1).alpha==0,"particle expires");
  }
  check(trail_particle(1234,2,0,.4)!=trail_particle(1234,2,1,.4),"distinct particles");
  check(valid_trail_fx("ghost")&&valid_trail_fx("ribbon")&&valid_trail_fx("particles")&&!valid_trail_fx("invalid"),"known trail modes");
  check(trail_redraw_needed({1000,-1},1100,600,"ribbon"),"held trail grows");
  check(!trail_redraw_needed({1000,-1},1600,600,"ribbon"),"saturated held ribbon stops repainting");
  check(!trail_redraw_needed({1000,-1},1600,600,"particles"),"expired particles stop repainting even when key remains held");
  check(trail_redraw_needed({1000,1500},1800,600,"solid")&&!trail_redraw_needed({1000,1500},2100,600,"solid"),"release moves and then clears");
  check(!trail_redraw_needed({1000,-1},1100,600,"off"),"disabled effects do not repaint");
  // Inertia travels quickly at first, then slows; it is a pure function
  // of event age, independent of how many frames were rendered.
  auto early=inertia_pulse(1000,1100,1000),mid=inertia_pulse(1000,1500,1000),late=inertia_pulse(1000,1900,1000);
  check(early&&mid&&late&&early->distance<mid->distance&&mid->distance<late->distance,"inertial motion");
  check(mid->distance-early->distance>late->distance-mid->distance&&early->alpha>mid->alpha&&mid->alpha>late->alpha,"velocity and opacity decay");
  check(!inertia_pulse(1000,999,1000)&&!inertia_pulse(1000,2000,1000),"inertia expires exactly");
  // Delayed copies are separate finite pulses, not extra input events.
  auto echoes=echo_pulses(1000,1200,1000,5);
  check(echoes.count==3,"only due echoes emitted");
  check(echoes.items[0].distance>echoes.items[1].distance&&echoes.items[1].distance>echoes.items[2].distance,"echoes follow primary");
  check(echoes.items[0].alpha>echoes.items[1].alpha&&echoes.items[1].alpha>echoes.items[2].alpha,"echo feedback decays");
  check(echo_pulses(1000,2000,1000,5).count==0&&echo_pulses(1000,999,1000,5).count==0,"echo lifetime bounded");
  check(echo_pulses(1000,1500,1000,100).count<=8,"echo count bounded");
  auto fuzz=fuzz_offset(1234,2,.37,5);
  check(fuzz==fuzz_offset(1234,2,.37,5)&&std::abs(fuzz)<=1&&fuzz!=fuzz_offset(1234,3,.37,5),"stable bounded lane fuzz");
  check(std::abs(fuzz_offset(1234,2,.4,5)-fuzz_offset(1234,2,.400001,5))<.001,"continuous fuzz interpolation");
  check(tremolo_alpha(0,5)>.9&&tremolo_alpha(.1,5)<.2&&tremolo_alpha(.2,5)>.9,"periodic tremolo");
  for(auto fx:{"inertia","echo","fuzz","tremolo"})check(valid_trail_fx(fx),"new effect recognized");
  check(!trail_redraw_needed({1000,-1},2000,1000,"inertia")&&!trail_redraw_needed({1000,1500},2000,1000,"echo"),"press effects stop on schedule even during a hold");
  check(valid_trail_fx("note")&&valid_trail_fx("release_rings"),"new visual trail modes");
  auto note=note_trail({1000,1200},1300,600,120);
  check(note&&note->span.near==20&&note->span.far==60&&note->head&&note->tail,"note head and release cap at observed boundaries");
  auto long_note=note_trail({1000,-1},2000,600,120);
  check(long_note&&!long_note->head&&!long_note->tail&&long_note->span.far==120,"clipped head and open sustain");
  check(!note_trail({1000,1200},1800,600,120),"expired note");
  check(!release_ring({1000,-1},1300,600)&&!release_ring({1000,1400},1300,600),"no release effect until observed release");
  Model interrupted(1);
  interrupted.edge(0,true,1000);interrupted.release_all(1200);
  check(!release_ring(interrupted.keys[0].trails.back(),1300,600),"synthetic release never emits ring");
  interrupted.edge(0,true,1400);interrupted.seed(0,true,1500);interrupted.edge(0,false,1600);
  check(!release_ring(interrupted.keys[0].trails.back(),1700,600),"reconciled hold never emits ring");
  interrupted.edge(0,true,1800);interrupted.seed(0,false,1900);
  check(interrupted.keys[0].trails.back().end==1900&&!release_ring(interrupted.keys[0].trails.back(),1950,600),"seed release closes incomplete decorative interval");
  auto ring=release_ring({1000,1200},1350,600);
  check(ring&&ring->distance==.25&&ring->alpha>.5&&ring->alpha<1,"release ring age and opacity");
  check(!release_ring({1000,1200},1800,600)&&!trail_redraw_needed({1000,-1},1300,600,"release_rings")&&trail_redraw_needed({1000,1200},1799,600,"release_rings"),"release effects finite and dormant while held");
  std::cout<<"trail geometry and deterministic particle bounds PASS\n";
}
