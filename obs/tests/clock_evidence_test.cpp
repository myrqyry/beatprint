#include "clock_bounds.hpp"
#include "overlay_model.hpp"
#include "practice.hpp"
#include "beatmap_view.hpp"
#include <iostream>
#include <random>
#include <stdexcept>
using namespace jkps;
void check(bool v,const char* s) { if(!v) throw std::runtime_error(s); }
int main() {
  // Same observable packets, same taps and residuals, different true phase.
  // 500 ms beat, quarter subdivision 125 ms, offset shift 125 ms.
  // Delays 25 vs 150 ms imply identical map and receive pairs.
  for(int i=0;i<8;++i) {
    double rx=1000+i*200, a=rx-25, b=rx-150+125;
    check(a==b,"indistinguishable delay/offset");
    check(std::remainder(a,125)==std::remainder(a+125,125),"harmonic alias");
  }
  std::mt19937 rng(20261229);
  std::uniform_real_distribution<double> jitter(0,250);
  int qualified_rate=0,qualified_phase=0,eligible=0,low_rate=0,low_phase=0;
  for(double alpha:{0.75,1.0,1.5}) for(int trial=0;trial<100;++trial) {
    ClockBounds wide,tight;
    double last=-1,now=0,map=0;
    for(int i=0;i<40;++i) {
      const double host=1000+i*200, delay=jitter(rng);
      now=host+delay;map=300+alpha*host;
      if(now<=last) continue; // discard reordered arrivals instead of backdating
      last=now;
      wide.observe(1,true,now,ClockObservation{map,now-250,now});
      tight.observe(1,true,now,ClockObservation{map,host-2,host+2<=now?host+2:now});
      for(auto* clock:{&wide,&tight}) {
        if(auto r=clock->rate(now)) check(r->lo<=alpha+1e-9 && r->hi>=alpha-1e-9,"rate containment");
        if(auto h=clock->host_at(map,now)) check(h->lo<=host+1e-8 && h->hi>=host-1e-8,"host containment");
      }
      if(i==7) {
        ++eligible;
        if(auto r=wide.rate(now);r&&r->hi-r->lo<=.06) ++qualified_rate;
        if(auto h=wide.host_at(map,now);h&&h->hi-h->lo<=20) ++qualified_phase;
        if(auto r=tight.rate(now);r&&r->hi-r->lo<=.06) ++low_rate;
        if(auto h=tight.host_at(map,now);h&&h->hi-h->lo<=20) ++low_phase;
      }
    }
    check(!wide.rate(last+501)&&!wide.host_at(map,last+501),"stale");
    wide.observe(1,false,last+1,{});
    check(!wide.rate(last+1),"pause invalidation");
    wide.observe(2,true,last+2,ClockObservation{0,last,last+2});
    check(!wide.rate(last+2),"new epoch");
  }
  // Equal tap/judgment counts and zero modulo error do not establish
  // note identity. A full quarter-beat shift has exactly the same residuals.
  for(int i=0;i<12;++i) {
    double press=500+i*125;
    check(std::remainder(press,125)==0 && std::remainder(press+125,125)==0,
          "perfect wrong-grid coincidence");
  }
  ClockBounds rewind;
  for(int i=0;i<8;++i)
    rewind.observe(1,true,1000+i*200,ClockObservation{double(i*200),998.+i*200,1000.+i*200});
  check(rewind.rate(2400).has_value(),"rate before rewind");
  rewind.observe(1,true,2401,ClockObservation{1399,2400,2401});
  check(!rewind.rate(2401),"one millisecond rewind invalidates");
  for(int i=0;i<8;++i)
    rewind.observe(2,true,3000+i*200,ClockObservation{double(i*200),2998.+i*200,3000.+i*200});
  check(rewind.rate(4400).has_value(),"reacquisition");
  check(!rewind.observe(2,true,4410,ClockObservation{9000,4409,4410}),"impossible clock jump");
  check(!rewind.rate(4410),"contradiction invalidates");
  ClockBounds constant;
  for(int i=0;i<10;++i) constant.observe(1,true,1000+i*200,ClockObservation{975.+i*200,750.+i*200,1000.+i*200});
  auto h=constant.host_at(2775,2800);
  check(h&&h->lo<=2650&&h->hi>=2775&&h->hi-h->lo>20,"constant-delay alias must stay ambiguous");
  constant.observe(1,true,2801,{});
  check(!constant.rate(2801),"no trusted sample bracket");
  Model m(2);
  PracticeTracker practice;
  for(int i=0;i<32;++i) {
    auto t=1000+i*60; m.edge(i%2,true,t);m.edge(i%2,false,t+20);
    practice.press(i%2,t);
  }
  m.advance(3000,500);
  const auto old=m.analytics_summary(); const auto count=m.total;
  const auto p=practice.view().session.presses;
  const auto calibrated=m.analytics_summary(AnalyticsPolicy{12000,12,150,1000,75,3});
  check(m.total==count && m.analytics_summary().rhythm==old.rhythm &&
        m.analytics_summary().rate.rolling==old.rate.rolling &&
        calibrated.rhythm.presses==old.rhythm.presses &&
        m.hold_summary(0).occupied==old.holds[0].occupied &&
        practice.view().session.presses==p,"physical model remains unchanged");
  check(map_ticks({},0,1000,4).empty()&&map_ticks({{500,250}},0,499,4).empty(),"no invented phase");
  std::cout<<"wide 250ms bracket at 1.4s: rate "<<qualified_rate<<"/"<<eligible
           <<", <=20ms host interval "<<qualified_phase<<"/"<<eligible<<"\n"
           <<"trusted +/-2ms sample bracket: rate "<<low_rate<<"/"<<eligible
           <<", <=20ms host interval "<<low_phase<<"/"<<eligible<<"\n"
           <<"300 seeded traces, containment, alias, pause, stale, epoch, physical-state checks passed\n";
}
