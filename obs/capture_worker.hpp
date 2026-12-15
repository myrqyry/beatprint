#pragma once
#include "overlay_model.hpp"
#include "tablet_input.hpp"
#include "pointer_sample.hpp"
#include "axis_sample.hpp"
#include "relative_sample.hpp"
#include <memory>
#include <utility>
namespace jkps {
struct CaptureBatch {
  std::vector<InputEvent> events;
  bool resync=false;
  uint64_t lost=0;
};
// Only configured lane edges are retained. A stalled consumer cannot
// grow the queue indefinitely; overflow explicitly loses analytics,
// reconciles held state, and continues collecting subsequent edges.
class CaptureBuffer {
  std::vector<bool> held;
  size_t capacity;
  CaptureBatch batch;
public:
  explicit CaptureBuffer(size_t lanes=0,size_t limit=8192):held(lanes),capacity(std::max(lanes+1,limit)){}
  void append(InputEvent event){
    if(event.lane>=held.size())return;
    held[event.lane]=event.down;
    if(batch.events.size()>=capacity){
      batch.lost+=batch.events.size()+1;
      batch.resync=true;batch.events.clear();
      for(size_t i=0;i<held.size();++i)batch.events.push_back({i,held[i],event.time,true});
    }else {
      if(batch.resync&&!batch.events.empty())event.time=std::max(event.time,batch.events.front().time);
      batch.events.push_back(event);
    }
  }
  size_t pending()const{return batch.events.size();}
  CaptureBatch take(){return std::exchange(batch,{});}
};
template<class Observe>
inline void apply_capture(Model& model,CaptureBatch& batch,Time reset_boundary,Observe&& observe){
  if(batch.resync&&!batch.events.empty())model.release_all(std::max(reset_boundary,batch.events.front().time));
  for(auto& e:batch.events)if(e.time<reset_boundary)e.seed=true;
  apply_events(model,batch.events,std::forward<Observe>(observe));
}
inline void apply_capture(Model& model,CaptureBatch& batch,Time reset_boundary){
  apply_capture(model,batch,reset_boundary,[](size_t,Time,bool){});
}
enum class KeyboardBackend {X11, Disabled, Evdev};
struct CaptureConfig {
  bool enabled=false;
  bool mouse_aim=false;
  std::vector<Binding> bindings;
  int pad_index=0,pad_threshold=65;
  std::string tablet_path,pad_path,encoder_path;
  std::array<int,2> encoder_codes{-1,-1};
  KeyboardBackend keyboard_backend=KeyboardBackend::X11;
  std::string keyboard_path,mouse_path;
  bool operator==(const CaptureConfig&)const=default;
};
struct CaptureStatus {
  bool keyboard_ready=false,pad_ready=false,tablet_ready=false;
  size_t keyboard_valid=0,pad_valid=0,pending=0;
  TabletState tablet;
  CompanionPointer mouse;
  AxisSamples axes;
  RelativeSamples relative;
  uint64_t lost=0,keyboard_session=0,pad_session=0,tablet_session=0;
  bool operator==(const CaptureStatus&)const=default;
};
// Cursor samples are feed-only for regular overlays, not visual state.
inline bool capture_visual_changed(CaptureStatus before,const CaptureStatus& after,bool show_mouse,bool show_axes=false,bool show_relative=false){
  if(!show_mouse)before.mouse=after.mouse;
  if(!show_axes)before.axes=after.axes;
  if(!show_relative)before.relative=after.relative;
  return before!=after;
}
// Called once at module unload, after sources have retired.
void shutdown_capture_hub();
class CaptureWorker {
  struct Impl;
  std::unique_ptr<Impl> impl;
public:
  CaptureWorker();
  ~CaptureWorker();
  bool configure(CaptureConfig);
  CaptureStatus status()const;
  CaptureBatch take();
  void shutdown();
};
}
