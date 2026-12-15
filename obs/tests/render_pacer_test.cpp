#include "render_pacer.hpp"
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(){
  RenderPacer p;
  check(p.can_submit(100,false),"initial request eligible");
  auto first=p.submitted(100);
  check(!p.can_submit(101,false)&&p.can_submit(101,true),"input bypasses animation interval");
  auto second=p.submitted(101);
  check(!p.overdue(179)&&p.overdue(180),"replacement cannot postpone no-progress deadline");
  check(p.accept(first,100,120,2000),"fresh completed frame");
  check(p.waiting()&&!p.overdue(199)&&p.overdue(200),"newer pending work retains progress deadline");
  check(p.accept(second,101,125,2000)&&!p.waiting(),"latest completion clears watchdog");
  check(!p.overdue(10000),"idle texture not treated as stalled");
  auto stale=p.submitted(200);
  check(!p.accept(stale,200,281,3000),"reject stale output before upload");
  p.fallback(281);
  check(!p.async_allowed(1280)&&p.async_allowed(1281)&&!p.waiting(),"bounded synchronous cooldown");
  check(!p.accept(stale,200,282,1000),"retired completion rejected");
  p.invalidate();
  check(p.async_allowed(282)&&p.can_submit(282,false),"settings invalidation clears pacing history");
  for(int i=0;i<20;++i){
    auto t=1000+i*100;auto id=p.submitted(t);
    check(p.accept(id,t,t+10,25000),"slow but fresh frames accepted");
  }
  check(p.interval_ms()==50,"expensive animation cadence capped at 20fps");
  check(!p.can_submit(2949,false)&&p.can_submit(2949,true)&&p.can_submit(2950,false),"urgent inputs bypass adaptive animation throttle");
  for(int i=0;i<40;++i){
    auto t=3000+i*100;auto id=p.submitted(t);check(p.accept(id,t,t+2,1000),"recovery");
  }
  check(p.interval_ms()==16,"cadence recovers when raster cost drops");
  std::cout<<"Render pacing urgency, progress deadline, stale rejection, cooldown and recovery PASS\n";
}
