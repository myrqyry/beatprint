#pragma once
#include "companion_raster.hpp"
#include "raster_lane.hpp"
#include <condition_variable>
#include <chrono>
#include <mutex>
#include <thread>
#include <utility>
namespace jkps {
// The Painter is constructed and destroyed on the worker. Jobs contain
// only value snapshots and immutable shared bytes. The consumer never
// waits for a raster; it can reuse its last uploaded texture instead.
template<class Job,class Painter> class RasterMailbox {
  using Clock=std::chrono::steady_clock;
  static double us(Clock::duration d){return std::chrono::duration<double,std::micro>(d).count();}
  struct Profile {
    RasterMetrics totals;
    RenderSamples queue,paint;
    Clock::time_point launch,queued;
  };
  std::unique_ptr<Profile> profile;
  std::mutex mutex;
  std::condition_variable cv;
  std::optional<Job> pending;
  bool pending_warmup=false;
  RasterWarmup warmup=RasterWarmup::Cold;
  std::optional<RasterFrame> completed;
  uint64_t generation=0;
  // One spare, never a queue. A full asynchronous overlay is capped at
  // four megapixels of BGRA; retain no larger allocation.
  static constexpr size_t max_spare_bytes=16*1024*1024;
  std::vector<uint8_t> spare;
  void keep_pixels(RasterFrame&& frame){
    if(frame.generation==generation&&!frame.failed&&
       frame.pixels.capacity()<=max_spare_bytes&&
       frame.pixels.capacity()>spare.capacity()){
      frame.pixels.clear();spare=std::move(frame.pixels);
    }
  }
  void release_spare(){std::vector<uint8_t>().swap(spare);}
  bool stopping=false;
  std::thread thread;
  RasterLane* lane;
  bool scheduled=false;
  std::unique_ptr<Painter> affine_painter;
  RasterLane::Ticket ticket{[](void* owner){static_cast<RasterMailbox*>(owner)->run_turn();},this};
  void paint_one(std::unique_lock<std::mutex>& lock,Painter* painter){
      auto job=std::move(*pending);pending.reset();
      const bool warming=std::exchange(pending_warmup,false);
      const auto epoch=generation;
      auto pixels=std::move(spare);
      const auto start=profile?Clock::now():Clock::time_point{};
      if(profile){
        const auto delay=us(start-profile->queued);
        if(!profile->totals.started)profile->totals.first_queue_us=delay;
        ++profile->totals.started;profile->queue.add(delay);
      }
      lock.unlock();
      RasterFrame frame;
      try{if(painter)frame=(*painter)(job,std::move(pixels));else frame.failed=true;}catch(...){frame.failed=true;}
      const auto elapsed=profile?us(Clock::now()-start):0.;
      frame.generation=epoch;
      lock.lock();
      if(profile){
        if(!profile->totals.finished)profile->totals.first_paint_us=elapsed;
        ++profile->totals.finished;profile->paint.add(elapsed);
        if(frame.failed)++profile->totals.failed;
        if(stopping||epoch!=generation)++profile->totals.retired;
      }
      if(!stopping&&epoch==generation&&warming){
        warmup=frame.failed?RasterWarmup::Failed:RasterWarmup::Ready;
        if(!frame.failed){
          if(profile)++profile->totals.warmed;
          keep_pixels(std::move(frame));
        }
      }else if(!stopping&&epoch==generation){
        if(profile){
          ++profile->totals.published;
          if(completed)++profile->totals.completed_replaced;
        }
        if(completed)keep_pixels(std::move(*completed));
        frame.ready_at=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
        completed=std::move(frame);
      }
  }
  void run(){
    std::unique_ptr<Painter> painter;
    try{painter=std::make_unique<Painter>();}catch(...){}
    const auto ready=profile?Clock::now():Clock::time_point{};
    std::unique_lock lock(mutex);
    if(profile)profile->totals.startup_us=us(ready-profile->launch);
    while(!stopping){
      cv.wait(lock,[&]{return stopping||pending.has_value();});
      if(stopping)break;
      paint_one(lock,painter.get());
    }
  }
  void run_turn(){
    std::unique_lock lock(mutex);
    if(!stopping&&pending){
      if(!affine_painter){
        try{affine_painter=std::make_unique<Painter>();}catch(...){}
        if(profile&&!profile->totals.started)profile->totals.startup_us=us(Clock::now()-profile->launch);
      }
      paint_one(lock,affine_painter.get());
    }
    if(stopping)affine_painter.reset();
    else if(pending){
      // Same lane, one turn per mailbox. A started lane cannot fail
      // to post while its owning pool is still alive.
      if(lane->post(ticket))return;
      clear_frames();warmup=RasterWarmup::Failed;affine_painter.reset();
    }
    scheduled=false;cv.notify_all();
  }
public:
  explicit RasterMailbox(bool instrument=false,RasterLane* executor=configured_raster_lane()):
    profile(instrument?std::make_unique<Profile>():nullptr),lane(executor){}
  RasterMailbox(const RasterMailbox&)=delete;
  ~RasterMailbox(){shutdown();}
private:
  bool enqueue(Job job,bool warming){
    std::lock_guard lock(mutex);
    if(stopping||warmup==RasterWarmup::Warming||warmup==RasterWarmup::Failed||
       (warming&&(warmup!=RasterWarmup::Cold||pending||completed)))return false;
    const auto queued=profile?Clock::now():Clock::time_point{};
    if(lane){
      if(!scheduled){
        if(profile&&!profile->totals.started)profile->launch=queued;
        if(!lane->post(ticket))return false;
        scheduled=true;
      }
    }else if(!thread.joinable()){
      if(profile)profile->launch=queued;
      try{thread=std::thread([this]{run();});}catch(...){return false;}
    }
    if(profile){
      ++profile->totals.submitted;
      if(pending)++profile->totals.pending_replaced;
      profile->queued=queued;
    }
    pending=std::move(job);pending_warmup=warming;
    if(warming){
      warmup=RasterWarmup::Warming;
      if(profile)++profile->totals.warmup_attempts;
    }
    cv.notify_one();return true;
  }
public:
  bool submit(Job job){return enqueue(std::move(job),false);}
  bool prepare(Job job){return enqueue(std::move(job),true);}
  bool shared_lane()const{return lane!=nullptr;}
  RasterWarmup warmup_state(){
    std::lock_guard lock(mutex);return warmup;
  }
  std::optional<RasterFrame> take(){
    std::lock_guard lock(mutex);
    if(profile&&completed)++profile->totals.taken;
    return std::exchange(completed,{});
  }
  // The render consumer calls this only after its upload has consumed
  // the bytes. A retired generation cannot refill the spare.
  void recycle(RasterFrame&& frame){
    std::lock_guard lock(mutex);
    if(!stopping)keep_pixels(std::move(frame));
  }
  size_t retained_pixel_capacity(){
    std::lock_guard lock(mutex);return spare.capacity();
  }
  RasterMetrics metrics(){
    std::lock_guard lock(mutex);
    if(!profile)return {};
    auto result=profile->totals;
    result.queue=profile->queue.summary();result.paint=profile->paint.summary();
    return result;
  }
private:
  void clear_frames(){
    if(profile){
      if(pending)++profile->totals.pending_invalidated;
      if(completed)++profile->totals.completed_invalidated;
    }
    if(warmup==RasterWarmup::Warming)warmup=RasterWarmup::Cold;
    ++generation;pending.reset();pending_warmup=false;completed.reset();release_spare();
  }
public:
  void invalidate(){
    std::lock_guard lock(mutex);clear_frames();
  }
  void shutdown(){
    {
      std::unique_lock lock(mutex);stopping=true;clear_frames();cv.notify_all();
      if(lane){
        if(!scheduled&&affine_painter){
          // The lane remains alive until all sources have retired.
          scheduled=lane->post(ticket);
          if(!scheduled)std::terminate();
        }
        cv.wait(lock,[&]{return !scheduled;});
      }
    }
    if(thread.joinable())thread.join();
  }
};
}
