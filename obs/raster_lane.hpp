#pragma once
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <string_view>
#include <thread>

namespace jkps {
// A FIFO of intrusive mailbox tickets, not raster jobs. A mailbox
// owns one ticket and requeues at the tail after one paint. All of
// its painter operations (including destruction) stay on this lane.
class RasterLane {
public:
  struct Ticket {
    void (*invoke)(void*);
    void* owner;
    Ticket* next=nullptr;
  };
private:
  std::mutex mutex;
  std::condition_variable cv;
  Ticket* head=nullptr;
  Ticket* tail=nullptr;
  bool stopping=false;
  std::thread worker;
  void run(){
    std::unique_lock lock(mutex);
    while(true){
      cv.wait(lock,[&]{return stopping||head;});
      if(!head)return;
      auto* ticket=head;head=ticket->next;
      if(!head)tail=nullptr;
      ticket->next=nullptr;
      const auto invoke=ticket->invoke;auto* owner=ticket->owner;
      lock.unlock();invoke(owner);lock.lock();
    }
  }
public:
  RasterLane()=default;
  RasterLane(const RasterLane&)=delete;
  ~RasterLane(){
    {std::lock_guard lock(mutex);stopping=true;cv.notify_one();}
    if(worker.joinable())worker.join();
  }
  bool post(Ticket& ticket){
    std::lock_guard lock(mutex);
    if(stopping)return false;
    if(!worker.joinable()){
      try{worker=std::thread([this]{run();});}catch(...){return false;}
    }
    if(tail)tail->next=&ticket;else head=&ticket;
    tail=&ticket;cv.notify_one();return true;
  }
};
// Shared across both painter types. Lazily start at most two lanes;
// the experimental mode is chosen before the mailbox's first job.
inline RasterLane* configured_raster_lane(){
  const auto* env=std::getenv("JKPS_SHARED_RASTER_WORKERS");
  if(!env||std::string_view(env)!="1")return nullptr;
  static std::array<RasterLane,2> lanes;
  static std::atomic<unsigned> next{0};
  return &lanes[next.fetch_add(1,std::memory_order_relaxed)%lanes.size()];
}
}
