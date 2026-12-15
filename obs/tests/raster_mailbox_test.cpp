#include "raster_mailbox.hpp"
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
using namespace jkps;
using namespace std::chrono_literals;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
struct Job {
  Time id;
  std::shared_ptr<std::promise<void>> entered;
  std::shared_future<void> release;
};
struct Painter {
  RasterFrame operator()(Job& job,std::vector<uint8_t> pixels){
    if(job.id<0)throw std::runtime_error("fixture failure");
    if(job.entered)job.entered->set_value();
    if(job.release.valid()&&job.release.wait_for(2s)!=std::future_status::ready)
      throw std::runtime_error("fixture gate timeout");
    RasterFrame f;f.model_time=job.id;f.pixels=std::move(pixels);f.pixels.assign(4096,static_cast<uint8_t>(job.id));return f;
  }
};
struct AffinityProbe {
  std::thread::id created,painted,destroyed;
  unsigned paints=0;
};
struct AffinityJob {std::shared_ptr<AffinityProbe> probe;};
struct AffinityPainter {
  const std::thread::id created=std::this_thread::get_id();
  std::shared_ptr<AffinityProbe> probe;
  ~AffinityPainter(){if(probe)probe->destroyed=std::this_thread::get_id();}
  RasterFrame operator()(AffinityJob& job,std::vector<uint8_t> pixels){
    probe=job.probe;probe->created=created;probe->painted=std::this_thread::get_id();++probe->paints;
    RasterFrame f;f.pixels=std::move(pixels);f.pixels.resize(4);return f;
  }
};
using Worker=RasterMailbox<Job,Painter>;
RasterFrame await(Worker& w,Time expected){
  for(int i=0;i<500;++i){
    if(auto f=w.take()){
      check(!f->failed,"unexpected raster failure");
      if(f->model_time==expected)return std::move(*f);
    }
    std::this_thread::sleep_for(2ms);
  }
  throw std::runtime_error("expected frame not delivered");
}
int main(){
  Worker w(true);
  auto entered=std::make_shared<std::promise<void>>();auto ready=entered->get_future();
  std::promise<void> release;
  check(w.submit({1,entered,release.get_future().share()}),"submit gated frame");
  check(ready.wait_for(1s)==std::future_status::ready,"frame in flight");
  for(int i=2;i<=100;++i)check(w.submit({i,{}, {}}),"replace pending frame");
  // Retire an actively painting frame and the complete pending backlog.
  w.invalidate();check(!w.take(),"no pre-invalidation output");
  auto next_entered=std::make_shared<std::promise<void>>();auto next_ready=next_entered->get_future();
  std::promise<void> next_release;
  check(w.submit({101,next_entered,next_release.get_future().share()}),"new generation");
  release.set_value();
  check(next_ready.wait_for(1s)==std::future_status::ready,"retired work finished");
  check(!w.take(),"retired in-flight result cannot publish");
  for(int i=102;i<300;++i)check(w.submit({i,{}, {}}),"replace new pending frame");
  next_release.set_value();
  await(w,299);
  check(!w.take(),"no historical backlog after latest frame");
  // A consumer may keep a frame while the producer renders a newer one.
  check(w.submit({300,{}, {}}),"first pool frame");
  auto held=await(w,300);
  const auto* address=held.pixels.data();
  check(w.submit({301,{}, {}}),"render while consumer holds previous pixels");
  auto next=await(w,301);
  check(next.pixels.data()!=address&&held.pixels.front()==uint8_t(300),"no overwrite of leased pixels");
  w.recycle(std::move(held));
  check(w.submit({302,{}, {}}),"reuse returned storage");
  auto reused=await(w,302);
  check(reused.pixels.data()==address&&reused.pixels.front()==uint8_t(302),"returned capacity reused");
  w.recycle(std::move(reused));
  w.invalidate();
  check(w.retained_pixel_capacity()==0,"invalidate drops retained memory");
  w.recycle(std::move(next));
  check(w.retained_pixel_capacity()==0,"retired lease cannot refill pool");
  check(w.submit({303,{}, {}}),"new generation after retirement");
  auto oversize=await(w,303);
  oversize.pixels.reserve(17*1024*1024);
  w.recycle(std::move(oversize));
  check(w.retained_pixel_capacity()==0,"oversized buffers not retained");
  w.shutdown();check(!w.submit({304,{}, {}})&&!w.take(),"shutdown clears and rejects");
  const auto metrics=w.metrics();
  check(metrics.submitted==303,"accepted submissions counted");
  check(metrics.started==7&&metrics.finished==7,"all executed paints including retired jobs counted");
  check(metrics.retired==1&&metrics.pending_replaced==295&&metrics.pending_invalidated==1,"retired and superseded work accounted");
  check(metrics.published==6&&metrics.taken>=5&&metrics.taken+metrics.completed_replaced==6,"published and taken frames accounted");
  check(metrics.queue.count==7&&metrics.paint.count==7&&metrics.startup_us>=0&&metrics.first_queue_us>=0&&metrics.first_paint_us>=0,"timings include retired first paint");
  // A warmup is real work, but its pixels can never reach the consumer.
  Worker warm(true);
  auto warming=std::make_shared<std::promise<void>>();auto warming_ready=warming->get_future();
  std::promise<void> finish_warm;
  check(warm.warmup_state()==RasterWarmup::Cold,"initial cold");
  check(warm.prepare({401,warming,finish_warm.get_future().share()}),"warmup accepted");
  check(warming_ready.wait_for(1s)==std::future_status::ready,"warmup executing");
  check(warm.warmup_state()==RasterWarmup::Warming&&!warm.take(),"warmup does not publish");
  check(!warm.prepare({402,{}, {}})&&!warm.submit({402,{}, {}}),"no duplicate or live submission while warming");
  warm.invalidate();
  check(warm.warmup_state()==RasterWarmup::Cold,"retire incomplete warmup");
  auto second=std::make_shared<std::promise<void>>();auto second_ready=second->get_future();
  std::promise<void> finish_second;
  check(warm.prepare({403,second,finish_second.get_future().share()}),"retry current generation");
  finish_warm.set_value();
  check(second_ready.wait_for(1s)==std::future_status::ready,"retired warmup finished");
  check(warm.warmup_state()==RasterWarmup::Warming&&!warm.take(),"retired warmup cannot mark ready");
  finish_second.set_value();
  for(int i=0;i<500&&warm.warmup_state()==RasterWarmup::Warming;++i)std::this_thread::sleep_for(2ms);
  check(warm.warmup_state()==RasterWarmup::Ready&&!warm.take(),"successful warmup never publishes pixels");
  check(warm.retained_pixel_capacity()>=4096,"warmup recycles storage");
  warm.invalidate();
  check(warm.warmup_state()==RasterWarmup::Ready,"warmed painter survives retirement");
  check(warm.submit({404,{}, {}}),"live submission after warmup");
  await(warm,404);warm.shutdown();
  auto warm_metrics=warm.metrics();
  check(warm_metrics.warmup_attempts==2&&warm_metrics.warmed==1&&warm_metrics.retired==1&&warm_metrics.published==1,"warmup disposition accounting");
  Worker failed(true);
  check(failed.prepare({-1,{}, {}}),"failed warmup submitted");
  for(int i=0;i<500&&failed.warmup_state()==RasterWarmup::Warming;++i)std::this_thread::sleep_for(2ms);
  check(failed.warmup_state()==RasterWarmup::Failed&&!failed.take()&&!failed.submit({405,{}, {}}),"failure stays synchronous");
  failed.shutdown();check(failed.metrics().failed==1&&failed.metrics().warmed==0,"failed warmup accounted");
  Worker quiet;
  check(quiet.submit({1,{}, {}}),"unprofiled submit");await(quiet,1);quiet.shutdown();
  check(quiet.metrics().submitted==0&&quiet.metrics().paint.count==0,"profiling opt-in");
  // Two mailboxes share one affine lane. A flood cannot jump ahead
  // of a peer already queued; each receives only its latest pending job.
  RasterLane lane;
  Worker busy(true,&lane),peer(true,&lane);
  auto gate=std::make_shared<std::promise<void>>();auto gate_ready=gate->get_future();
  std::promise<void> finish;
  check(busy.submit({501,gate,finish.get_future().share()}),"shared lane gated job");
  check(gate_ready.wait_for(1s)==std::future_status::ready,"shared job running");
  auto peer_gate=std::make_shared<std::promise<void>>();auto peer_ready=peer_gate->get_future();
  std::promise<void> finish_peer;
  check(peer.submit({502,peer_gate,finish_peer.get_future().share()}),"peer queued");
  for(int i=503;i<600;++i)check(busy.submit({i,{}, {}}),"coalesce shared backlog");
  finish.set_value();
  check(peer_ready.wait_for(1s)==std::future_status::ready,"peer serviced before flood");
  check(busy.metrics().started==1,"one job per mailbox turn");
  busy.invalidate();
  finish_peer.set_value();
  await(peer,502);
  check(busy.submit({600,{}, {}}),"shared mailbox resumes after retirement");
  await(busy,600);
  busy.shutdown();check(!busy.submit({601,{}, {}}),"shared shutdown rejects work");
  check(peer.submit({602,{}, {}}),"peer survives shared shutdown");
  await(peer,602);peer.shutdown();
  check(busy.metrics().started==2&&busy.metrics().pending_replaced==96,"shared queue accounting");
  {
    auto first=std::make_shared<AffinityProbe>(),second=std::make_shared<AffinityProbe>();
    RasterMailbox<AffinityJob,AffinityPainter> a(false,&lane),b(false,&lane);
    auto render=[&](auto& worker,const auto& probe){
      check(worker.submit({probe}),"affine job");
      for(int i=0;i<500;++i){if(worker.take())return;std::this_thread::sleep_for(2ms);}
      throw std::runtime_error("affine paint unavailable");
    };
    render(a,first);render(b,second);render(a,first);
    a.shutdown();b.shutdown();
    check(first->paints==2&&second->paints==1,"separate painter instances");
    check(first->created==first->painted&&first->painted==first->destroyed&&
          second->created==second->painted&&second->painted==second->destroyed&&
          first->created==second->created&&first->created!=std::this_thread::get_id(),
          "construction, paints and destruction stay on same shared worker");
  }
  std::cout<<"Raster mailbox in-flight retirement and bounded latest-wins handoff PASS\n";
}
