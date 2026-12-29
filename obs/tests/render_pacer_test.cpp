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
  RenderDeadline deadline;
  check(!deadline.target(0)&&deadline.permits(0,true),"cold scheduler abstains");
  for(int i=0;i<8;++i){deadline.render(100+16*i);deadline.completed(90+16*i,95+16*i);}
  const auto target=deadline.target(213);
  check(target&&*target==228,"measured 16ms cadence and service lead");
  check(deadline.permits(213,false)&&!deadline.permits(213,true),"avoid pending animation replacement");
  deadline.submitted(213);
  check(!deadline.permits(216,false)&&deadline.permits(226,false),"at most one request per predicted consumer slot");
  deadline.render(400);
  check(!deadline.target(400)&&deadline.permits(400,true),"idle/irregular cadence returns to baseline");
  RenderPacer predictive;predictive.enable_deadline(true);
  for(int i=0;i<8;++i){
    auto t=100+i*16;predictive.observe_render(t);
    if(i)check(predictive.accept(i,t-16,t,3000,t-10),"completed service evidence");
    predictive.submitted(t);
  }
  predictive.observe_render(228);
  check(!predictive.can_submit(228,false)&&predictive.can_submit(228,true),"urgent bypass preserved under deadline policy");
  check(predictive.overdue(300),"watchdog still bounds stalled producer");
  predictive.fallback(300);
  check(!predictive.async_allowed(1299)&&predictive.async_allowed(1300),"deadline fallback retains cooldown");
  std::cout<<"Render pacing urgency, progress deadline, stale rejection, cooldown and recovery PASS\n";
}
