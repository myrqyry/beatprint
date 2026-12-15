#include "capture_worker.hpp"
#include "x11_input.hpp"
#include "shared_pad.hpp"
#include "event_input.hpp"
#include <sys/eventfd.h>
#include <poll.h>
#include <mutex>
#include <thread>
#include <map>
#include <set>
#include <array>
#include <cerrno>
namespace jkps {
namespace {
struct Client {
  const CaptureConfig config;
  const bool wants_keyboard,wants_pad;
  std::mutex mutex;
  bool active=true;
  CaptureBuffer buffer;
  CaptureStatus published;
  // The fields below are accessed only by the single device worker.
  CaptureStatus next;
  std::vector<InputEvent> events;
  std::vector<X11Code> codes;
  PadDecoder pad_decoder;
  std::vector<std::optional<EventCode>> event_codes;
  std::vector<uint64_t> event_sessions;
  std::optional<InputIdentity> pad_identity,tablet_identity;
  explicit Client(CaptureConfig c):config(std::move(c)),
    wants_keyboard(std::any_of(config.bindings.begin(),config.bindings.end(),[](auto& b){return !is_pad_name(b.name);})),
    wants_pad(std::any_of(config.bindings.begin(),config.bindings.end(),[](auto& b){return is_pad_name(b.name);})),
    buffer(config.bindings.size()){
    if(config.keyboard_backend==KeyboardBackend::Evdev){
      event_sessions.resize(config.bindings.size());
      for(auto& b:config.bindings){
        auto code=event_binding(b.name);
        if(code&&std::find(event_codes.begin(),event_codes.end(),code)!=event_codes.end())code.reset();
        event_codes.push_back(code);
      }
    }
  }
  void publish(){
    std::stable_sort(events.begin(),events.end(),[](auto& a,auto& b){return a.time<b.time;});
    std::lock_guard lock(mutex);
    if(active){
      for(auto& e:events)buffer.append(e);
      next.lost=published.lost;published=next;
    }
    events.clear();
  }
  void retire(){
    std::lock_guard lock(mutex);active=false;buffer=CaptureBuffer{};published={};
  }
};
struct PadSession {SharedPadDevice device;Time retry=0;uint64_t id=0;};
struct EventSession {EventInput device;Time retry=0;uint64_t id=0;};
struct TabletSession {TabletInput device;Time retry=0;uint64_t id=0;};
class CaptureHub {
  std::mutex mutex;
  std::vector<std::shared_ptr<Client>> clients;
  int wake_fd=-1;
  bool stopping=false,failed=false;
  std::thread worker;
  void wake(){
    if(wake_fd<0)return;
    uint64_t one=1;while(write(wake_fd,&one,sizeof one)<0&&errno==EINTR){}
  }
  void run(){
    X11Input keyboard;
    X11MousePointer mouse_pointer;
    CompanionPointer mouse_state;
    Time mouse_sample_at=0,retry_mouse=0;
    constexpr Time mouse_interval=16;
    std::array<bool,X11Input::physical_count> held{};
    uint64_t serial=0,keyboard_id=0;
    Time retry_keyboard=0;
    std::map<InputIdentity,PadSession> pads;
    std::map<InputIdentity,TabletSession> tablets;
    std::map<InputIdentity,EventSession> event_devices;
    std::map<std::string,std::optional<InputIdentity>> pad_resolved,tablet_resolved;
    Time resolve_again=0;
    while(true){
      std::vector<std::shared_ptr<Client>> current;
      {std::lock_guard lock(mutex);if(stopping)break;current=clients;}
      bool want_keyboard=false,want_mouse=false;
      std::set<InputIdentity> want_pads,want_tablets;
      struct EventLane {Client* client;size_t lane;EventCode code;};
      std::map<InputIdentity,std::vector<EventLane>> want_events;
      struct EncoderLane {Client* client;size_t side;int code;};
      std::map<InputIdentity,std::vector<EncoderLane>> want_relative;
      const auto identity_now=input_clock_ms();
      if(identity_now>=resolve_again||current.empty()){
        pad_resolved.clear();tablet_resolved.clear();resolve_again=identity_now+250;
      }
      if(pad_resolved.size()>128||tablet_resolved.size()>128){
        pad_resolved.clear();tablet_resolved.clear();
      }
      auto resolve=[&](auto& cache,const std::string& selection,InputKind kind){
        auto [it,inserted]=cache.try_emplace(selection);
        if(inserted)it->second=resolve_input("/dev/input",selection,kind);
        return it->second;
      };
      for(auto& c:current){
        want_mouse|=c->config.mouse_aim;
        c->next.relative={};
        const auto& encoder=c->config.encoder_codes;
        if(!c->config.encoder_path.empty()&&(relative_code(encoder[0])||relative_code(encoder[1]))){
          auto identity=resolve(tablet_resolved,input_relative(c->config.encoder_path,InputKind::Tablet),InputKind::Tablet);
          if(identity){
            want_events.try_emplace(*identity);
            for(size_t side=0;side<2;++side)
              if(relative_code(encoder[side])&&(side==0||encoder[side]!=encoder[0]))
                want_relative[*identity].push_back({c.get(),side,encoder[side]});
          }
        }
        want_keyboard|=c->wants_keyboard&&c->config.keyboard_backend==KeyboardBackend::X11;
        if(c->config.keyboard_backend==KeyboardBackend::Evdev){
          auto key=resolve(tablet_resolved,input_relative(c->config.keyboard_path,InputKind::Tablet),InputKind::Tablet);
          auto mouse=resolve(tablet_resolved,input_relative(c->config.mouse_path,InputKind::Tablet),InputKind::Tablet);
          c->next.keyboard_ready=false;c->next.keyboard_valid=0;c->next.keyboard_session=0;
          for(size_t i=0;i<c->event_codes.size();++i)if(auto code=c->event_codes[i]){
            const auto& identity=code->mouse()?mouse:key;
            if(identity)want_events[*identity].push_back({c.get(),i,*code});
            else if(c->event_sessions[i]){
              c->events.push_back({i,false,input_clock_ms(),true});c->event_sessions[i]=0;
            }
          }
        }
        if(c->wants_pad){
          auto identity=resolve(pad_resolved,pad_selection(c->config.pad_index,c->config.pad_path),InputKind::Joystick);
          if(identity!=c->pad_identity){
            c->pad_decoder.disconnect(c->events,input_clock_ms());
            c->next.pad_ready=false;c->next.pad_valid=0;c->next.pad_session=0;
            c->pad_identity=identity;
          }
          if(identity)want_pads.insert(*identity);
        }
        if(!c->config.tablet_path.empty()){
          c->tablet_identity=resolve(tablet_resolved,input_relative(c->config.tablet_path,InputKind::Tablet),InputKind::Tablet);
          if(c->tablet_identity)want_tablets.insert(*c->tablet_identity);
          else{c->next.tablet_ready=false;c->next.tablet={};c->next.tablet_session=0;}
        }
      }
      if(!want_keyboard){if(!keyboard.suspend())keyboard.close();held.fill(false);keyboard_id=0;retry_keyboard=0;}
      std::erase_if(pads,[&](auto& item){return !want_pads.contains(item.first);});
      std::erase_if(tablets,[&](auto& item){return !want_tablets.contains(item.first);});
      std::erase_if(event_devices,[&](auto& item){return !want_events.contains(item.first);});
      auto now=input_clock_ms();
      if(want_keyboard&&!keyboard.ready()&&now>=retry_keyboard){
        Model initial(X11Input::physical_count);
        if(keyboard.open_physical(initial,now)){
          keyboard_id=++serial;
          for(size_t i=0;i<held.size();++i)held[i]=initial.keys[i].down;
        }
        retry_keyboard=now+5000;
      }
      // Drain existing subscriptions before attaching new mappings.
      // Unconfigured raw events are never placed in a subscriber queue.
      if(keyboard.ready()){
        auto edges=keyboard.collect(input_clock_ms());
        for(auto& e:edges){
          held[e.lane]=e.down;
          for(auto& c:current)if(c->config.keyboard_backend==KeyboardBackend::X11&&c->next.keyboard_session==keyboard_id){
            for(size_t i=0;i<c->codes.size();++i){
              auto code=c->codes[i];
              if(code.value&&X11Input::physical_index(code)==e.lane)c->events.push_back({i,e.down,e.time,false});
            }
          }
        }
        for(auto& c:current)if(c->config.keyboard_backend==KeyboardBackend::X11&&c->wants_keyboard&&c->next.keyboard_session!=keyboard_id){
          c->codes.clear();c->next.keyboard_valid=0;
          for(auto& b:c->config.bindings){
            auto code=keyboard.resolve(b.name);
            if(std::find(c->codes.begin(),c->codes.end(),code)!=c->codes.end())code.value=0;
            c->codes.push_back(code);if(code.value)++c->next.keyboard_valid;
          }
          auto seed_time=input_clock_ms();
          for(size_t i=0;i<c->codes.size();++i){
            auto code=c->codes[i];
            if(!is_pad_name(c->config.bindings[i].name))
              c->events.push_back({i,code.value&&held[X11Input::physical_index(code)],seed_time,true});
          }
          c->next.keyboard_ready=true;c->next.keyboard_session=keyboard_id;
        }
      }
      for(auto& [identity,lanes]:want_events){
        auto& session=event_devices.try_emplace(identity).first->second;
        if(!session.device.ready()&&now>=session.retry){
          if(session.device.open(identity))session.id=++serial;
          session.retry=now+3000;
        }
        std::vector<EventCode> wanted;
        for(auto& lane:lanes)if(session.device.supports(lane.code)&&
           std::find(wanted.begin(),wanted.end(),lane.code)==wanted.end())wanted.push_back(lane.code);
        std::vector<int> relative_codes;
        auto relative=want_relative.find(identity);
        if(relative!=want_relative.end())for(const auto& lane:relative->second)
          if(std::find(relative_codes.begin(),relative_codes.end(),lane.code)==relative_codes.end())relative_codes.push_back(lane.code);
        session.device.configure_relative(std::move(relative_codes));
        auto edges=session.device.collect(wanted,input_clock_ms());
        if(relative!=want_relative.end())for(const auto& lane:relative->second){
          auto value=session.device.relative(lane.code);
          if(value.valid)value.session=session.id;
          lane.client->next.relative[lane.side]=value;
        }
        for(auto& lane:lanes){
          auto& c=*lane.client;
          auto& id=c.event_sessions[lane.lane];
          // Deliver edges already collected before the descriptor disconnected.
          // A new subscriber only seeds current state and never replays them.
          if(id&&id==session.id)for(auto& e:edges)if(e.code==lane.code)
            c.events.push_back({lane.lane,e.down,e.time,e.seed});
          if(!session.device.supports(lane.code)){
            if(id)c.events.push_back({lane.lane,false,input_clock_ms(),true});
            id=0;continue;
          }
          c.next.keyboard_ready=true;++c.next.keyboard_valid;
          c.next.keyboard_session=session.id;
          if(id!=session.id){
            if(id)c.events.push_back({lane.lane,false,input_clock_ms(),true});
            c.events.push_back({lane.lane,session.device.down(lane.code),input_clock_ms(),true});
            id=session.id;
          }
        }
      }
      for(const auto& index:want_pads){
        auto& session=pads.try_emplace(index).first->second;
        bool opened=false;
        if(!session.device.ready()&&now>=session.retry){
          if(session.device.open(index)){session.id=++serial;opened=true;}
          session.retry=now+5000;
        }
        if(!session.device.ready())continue;
        auto initialize=[&](Client& c){
          c.pad_decoder=session.device.decoder(c.config.bindings,c.config.pad_threshold);
          session.device.stream.seed(c.pad_decoder,input_clock_ms(),c.events);
          c.next.pad_valid=c.pad_decoder.valid_count();c.next.pad_ready=true;c.next.pad_session=session.id;
        };
        if(opened)for(auto& c:current)if(c->pad_identity&&*c->pad_identity==index)initialize(*c);
        auto samples=session.device.stream.read_events(session.device.descriptor(),input_clock_ms());
        for(auto& c:current)if(c->pad_identity&&*c->pad_identity==index){
          if(c->next.pad_session==session.id){
            for(auto& e:samples.events)PadStream::dispatch(c->pad_decoder,e,c->events);
            if(samples.disconnected)c->pad_decoder.disconnect(c->events,input_clock_ms());
          }else if(!samples.disconnected)initialize(*c);
          if(samples.disconnected){
            c->next.pad_ready=false;c->next.pad_valid=0;c->next.pad_session=0;
          }
        }
        if(samples.disconnected){session.device.close();session.retry=now+5000;resolve_again=0;}
      }
      for(auto& path:want_tablets){
        auto& session=tablets.try_emplace(path).first->second;
        if(!session.device.ready()&&now>=session.retry){
          if(session.device.open(path))session.id=++serial;
          session.retry=now+3000;
        }
        const bool was_ready=session.device.ready();
        session.device.collect();
        if(was_ready&&!session.device.ready()){session.retry=now+3000;resolve_again=0;}
        for(auto& c:current)if(c->tablet_identity&&*c->tablet_identity==path){
          c->next.tablet_ready=session.device.ready();c->next.tablet=session.device.state();
          c->next.tablet_session=session.device.ready()?session.id:0;
        }
      }
      if(!want_mouse){
        mouse_pointer.suspend();mouse_state={};mouse_sample_at=retry_mouse=0;
      }else{
        const auto sample_now=input_clock_ms();
        if(!mouse_pointer.ready()&&sample_now>=retry_mouse){
          mouse_pointer.open();retry_mouse=sample_now+5000;
        }
        if(mouse_pointer.ready()&&sample_now>=mouse_sample_at){
          mouse_state=mouse_pointer.sample(sample_now);
          mouse_sample_at=sample_now+mouse_interval;
        }
      }
      for(auto& c:current){
        c->next.mouse=c->config.mouse_aim?mouse_state:CompanionPointer{};
        c->next.axes=c->next.pad_ready?c->pad_decoder.axis_samples():AxisSamples{};
        c->publish();
      }
      std::vector<pollfd> fds{{wake_fd,POLLIN,0},{keyboard.descriptor(),POLLIN,0}};
      for(auto& [index,pad]:pads)fds.push_back({pad.device.descriptor(),POLLIN,0});
      for(auto& [path,tablet]:tablets)fds.push_back({tablet.device.descriptor(),POLLIN,0});
      for(auto& [identity,event]:event_devices)fds.push_back({event.device.descriptor(),POLLIN,0});
      const bool buffered=keyboard.buffered()||std::any_of(event_devices.begin(),event_devices.end(),
        [](auto& entry){return entry.second.device.buffered();})||
        std::any_of(tablets.begin(),tablets.end(),[](auto& entry){return entry.second.device.buffered();});
      const int timeout=current.empty()?-1:buffered?0:
        want_mouse&&mouse_pointer.ready()?int(std::clamp(mouse_sample_at-input_clock_ms(),Time(0),mouse_interval)):100;
      int rc;do{rc=poll(fds.data(),fds.size(),timeout);}while(rc<0&&errno==EINTR);
      if(fds[0].revents&POLLIN){uint64_t n;while(read(wake_fd,&n,sizeof n)<0&&errno==EINTR){}}
    }
  }
public:
  ~CaptureHub(){shutdown();}
  void shutdown(){
    {std::lock_guard lock(mutex);stopping=true;wake();}
    if(worker.joinable())worker.join();
    std::lock_guard lock(mutex);
    for(auto& c:clients)c->retire();
    clients.clear();
    if(wake_fd>=0){::close(wake_fd);wake_fd=-1;}
  }
  std::shared_ptr<Client> attach(CaptureConfig c,const std::shared_ptr<Client>& previous={}){
    auto client=std::make_shared<Client>(std::move(c));
    std::lock_guard lock(mutex);
    if(stopping||failed)return {};
    if(!worker.joinable()){
      wake_fd=eventfd(0,EFD_NONBLOCK|EFD_CLOEXEC);
      if(wake_fd<0)return {};
      try{worker=std::thread([this]{
        try{run();}catch(...){
          std::lock_guard guard(mutex);failed=true;
          for(auto& c:clients){
            std::lock_guard guard(c->mutex);
            c->buffer=CaptureBuffer(c->config.bindings.size());
            auto now=input_clock_ms();
            for(size_t i=0;i<c->config.bindings.size();++i)c->buffer.append({i,false,now,true});
            c->published={};c->active=false;
          }
          clients.clear();
        }
      });}catch(...){::close(wake_fd);wake_fd=-1;return {};}
    }
    // Atomically replace the subscriber so an unchanged physical device
    // never becomes briefly unreferenced during configuration changes.
    clients.push_back(client);
    if(previous){previous->retire();std::erase(clients,previous);}
    wake();return client;
  }
  void detach(const std::shared_ptr<Client>& c){
    if(!c)return;
    std::lock_guard lock(mutex);c->retire();
    std::erase(clients,c);wake();
  }
};
CaptureHub& hub(){static CaptureHub instance;return instance;}
}
void shutdown_capture_hub(){hub().shutdown();}
struct CaptureWorker::Impl {
  mutable std::mutex mutex;
  CaptureConfig config;
  std::shared_ptr<Client> client;
  bool stopping=false;
  ~Impl(){if(client)hub().detach(client);}
};
CaptureWorker::CaptureWorker():impl(std::make_unique<Impl>()){}
CaptureWorker::~CaptureWorker()=default;
bool CaptureWorker::configure(CaptureConfig config){
  for(auto& b:config.bindings)b.label.clear();
  if(!config.enabled)config={};
  std::lock_guard lock(impl->mutex);
  if(impl->stopping||impl->config==config)return false;
  auto previous=impl->client;
  impl->config=std::move(config);
  impl->client.reset();
  if(impl->config.enabled){
    try{impl->client=hub().attach(impl->config,previous);}catch(...){}
  }
  if(previous&&!impl->client)hub().detach(previous);
  return true;
}
CaptureStatus CaptureWorker::status()const{
  std::lock_guard lock(impl->mutex);
  if(!impl->client)return {};
  auto& c=*impl->client;std::lock_guard guard(c.mutex);
  auto result=c.published;result.pending=c.buffer.pending();return result;
}
CaptureBatch CaptureWorker::take(){
  std::lock_guard lock(impl->mutex);
  if(!impl->client)return {};
  auto& c=*impl->client;std::lock_guard guard(c.mutex);
  auto result=c.buffer.take();c.published.lost+=result.lost;return result;
}
void CaptureWorker::shutdown(){
  std::lock_guard lock(impl->mutex);impl->stopping=true;
  if(impl->client){hub().detach(impl->client);impl->client.reset();}
  impl->config={};
}
}
