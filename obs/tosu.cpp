#include "tosu.hpp"
#include "input_clock.hpp"
#include "local_http.hpp"
#include <QCryptographicHash>
#include "stream_companion.hpp"
#include "appbridge_telemetry.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <curl/curl.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include <thread>
#include <chrono>
#include <map>
#include <utility>
namespace jkps {
std::optional<TosuSnapshot> parse_tosu(std::string_view json,bool include_map){
  if(json.size()>2*1024*1024)return {};
  QJsonParseError err;
  auto doc=QJsonDocument::fromJson(QByteArray(json.data(),qsizetype(json.size())),&err);
  if(err.error!=QJsonParseError::NoError || !doc.isObject())return {};
  auto root=doc.object(),state=root.value("state").toObject();
  if(!state.value("number").isDouble())return {};
  const auto raw=state.value("number").toDouble(-1);
  if(!std::isfinite(raw)||raw!=std::floor(raw)||raw<0||raw>1000)return {};
  TosuSnapshot s;s.playing=int(raw)==2;s.context.activity=tosu_activity(int(raw));
  auto mode=[&](QJsonObject o){
    auto v=o.value("mode").toObject().value("number");
    double n=v.toDouble(-1);return n>=0&&n<=3&&std::floor(n)==n?int(n):-1;
  };
  if(s.playing)s.context.mode=mode(root.value("play").toObject());
  else if(s.context.activity==Activity::results){
    s.context.mode=mode(root.value("resultsScreen").toObject());
    if(s.context.mode<0)s.context.mode=mode(root.value("resultScreen").toObject());
  }else s.context.mode=mode(root.value("settings").toObject());
  auto map=root.value("beatmap").toObject();
  s.title=map.value("title").toString().left(180).toStdString();
  s.artist=map.value("artist").toString().left(180).toStdString();
  s.difficulty=map.value("version").toString().left(180).toStdString();
  s.mapper=map.value("mapper").toString().left(180).toStdString();
  auto checksum=map.value("checksum").toString().left(128);
  if(!checksum.isEmpty()||!s.title.empty()){
    QJsonArray identity{checksum,map.value("id"),map.value("set"),QString::fromStdString(s.title),QString::fromStdString(s.artist),QString::fromStdString(s.difficulty),
      root.value("files").toObject().value("background")};
    s.art_key=QCryptographicHash::hash(QJsonDocument(identity).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex().toStdString();
  }
  auto number=[](QJsonValue v,double min,double max)->std::optional<double>{
    if(!v.isDouble())return {};
    double n=v.toDouble();return std::isfinite(n)&&n>=min&&n<=max?std::optional<double>(n):std::nullopt;
  };
  auto stats=map.value("stats").toObject();
  auto integer=[&](QJsonValue v,double max){auto n=number(v,0,max);if(n&&std::floor(*n)!=*n)n.reset();return n;};
  s.bpm=number(stats.value("bpm").toObject().value("common"),1,2000);
  s.stars=number(stats.value("stars").toObject().value("total"),0,1000);
  s.map_combo=integer(stats.value("maxCombo"),10000000);
  auto time=map.value("time").toObject();
  auto live=number(time.value("live"),-600000,100000000),last=number(time.value("lastObject"),1,100000000);
  s.map_length_ms=last;
  auto graph=root.value("performance").toObject().value("graph").toObject();
  auto axis=graph.value("xaxis").toArray();auto series=graph.value("series").toArray();
  if(include_map && axis.size()<=65536 && series.size()<=32){
    std::vector<std::optional<double>> peak(size_t(axis.size()));
    for(const auto& item:series){
      auto a=item.toObject().value("data").toArray();if(a.size()!=axis.size())continue;
      for(qsizetype i=0;i<a.size();++i)
        if(auto v=number(a.at(i),0,100000000);v&&(!peak[size_t(i)]||*v>*peak[size_t(i)]))peak[size_t(i)]=v;
    }
    for(qsizetype i=0;i<axis.size();++i)
      if(auto t=number(axis.at(i),0,100000000);t&&peak[size_t(i)])s.strain.push_back({*t,*peak[size_t(i)]});
    normalize_strain(s.strain);
  }
  if(!s.playing)return s;
  s.map_time_ms=live;
  auto play=root.value("play").toObject();
  s.mods=play.value("mods").toObject().value("name").toString().left(180).toStdString();
  auto breaking=map.value("isBreak");
  if(breaking.isBool())s.in_break=breaking.toBool();
  s.accuracy=number(play.value("accuracy"),0,100);s.combo=number(play.value("combo").toObject().value("current"),0,10000000);
  auto hits=play.value("hits").toObject();
  auto counter=[&](const char* key){auto n=number(hits.value(key),0,10000000);if(n&&std::floor(*n)!=*n)n.reset();return n;};
  s.misses=counter("0");s.slider_breaks=counter("sliderBreaks");
  s.hit300=counter("300");s.hit100=counter("100");s.hit50=counter("50");s.geki=counter("geki");s.katu=counter("katu");
  s.score=integer(play.value("score"),9007199254740991.);
  s.best_combo=integer(play.value("combo").toObject().value("max"),10000000);
  s.pp=number(play.value("pp").toObject().value("current"),0,10000000);s.ur=number(play.value("unstableRate"),0,100000);
  if(live&&last)s.progress=std::clamp(*live / *last,0.,1.);
  auto arr=play.value("hitErrorArray").toArray();
  for(qsizetype i=std::max<qsizetype>(0,arr.size()-64);i<arr.size();++i)
    if(auto n=number(arr.at(i),-2000,2000))s.errors.push_back(*n);
  return s;
}
static size_t receive(char* p,size_t size,size_t nmemb,void* context){
  auto& buf=*static_cast<std::string*>(context);
  if(size && nmemb>(2*1024*1024-buf.size())/size)return 0;
  const auto n=size*nmemb;
  try{buf.append(p,n);return n;}catch(...){return 0;}
}
namespace {
using CurlHandle=std::unique_ptr<CURL,decltype(&curl_easy_cleanup)>;
CurlHandle make_curl(){return CurlHandle(initialize_curl()?curl_easy_init():nullptr,curl_easy_cleanup);}
std::optional<TosuSnapshot> fetch_with_handle(CURL* h,int port,bool include_map,int64_t* received=nullptr){
  if(!h||port<1||port>65535)return {};
  std::string body,url="http://127.0.0.1:"+std::to_string(port)+"/json/v2";
  curl_easy_setopt(h,CURLOPT_URL,url.c_str());curl_easy_setopt(h,CURLOPT_PROXY,"");
  curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,0L);curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
  curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT_MS,150L);curl_easy_setopt(h,CURLOPT_TIMEOUT_MS,350L);
  curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(h,CURLOPT_WRITEDATA,&body);
  if(curl_easy_perform(h)!=CURLE_OK)return {};
  if(received)*received=input_clock_ms();
  long code=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&code);
  if(code!=200)return {};
  auto next=parse_tosu(body,include_map);
  if(next)next->transport=TelemetryTransport::Http;
  return next;
}
// The registry owns sessions while they are active and briefly after the
// final subscriber leaves. A reaper retires worker threads off the OBS
// tick/settings thread; unsubscribe invalidates data immediately.
std::atomic<uint64_t> telemetry_epoch{0};
class SharedTelemetry {
  const int port;
  const TelemetryProvider provider;
  mutable std::mutex mutex;
  std::condition_variable cv;
  bool stopping=false,map=false;
  unsigned clients=0;
  uint64_t generation=0,continuity=0;
  std::shared_ptr<const TosuSnapshot> latest,compact;
  TelemetryHealth status;
  int64_t received_ms=-1,map_received_ms=-1;
  uint64_t clock_epoch=0;
  unsigned consecutive=0;
  std::thread worker;
public:
  SharedTelemetry(TelemetryProvider p,int n):port(n),provider(p),worker([this]{run();}){}
  ~SharedTelemetry(){
    {std::lock_guard lock(mutex);stopping=true;cv.notify_all();}
    if(worker.joinable())worker.join();
  }
  void subscribe(bool wants_map){
    std::lock_guard lock(mutex);
    if(clients++==0){++generation;map=wants_map;latest.reset();compact.reset();status={};status.phase=TelemetryPhase::Connecting;consecutive=0;}
    else upgrade_locked(wants_map);
    cv.notify_all();
  }
  void upgrade(bool wants_map){std::lock_guard lock(mutex);upgrade_locked(wants_map);}
  void unsubscribe(){
    std::lock_guard lock(mutex);
    if(clients&&--clients==0){++generation;latest.reset();compact.reset();map=false;status={};consecutive=0;cv.notify_all();}
  }
  std::shared_ptr<const TosuSnapshot> snapshot(bool include_map)const{
    std::lock_guard lock(mutex);return include_map?latest:compact;
  }
  TelemetryHealth health()const{std::lock_guard lock(mutex);return status;}
  TelemetryReceipt receipt(bool include_map)const{
    std::lock_guard lock(mutex);
    auto data=include_map?latest:compact;
    return data?TelemetryReceipt{data,received_ms,map_received_ms,clock_epoch}:TelemetryReceipt{};
  }
private:
  struct Publication {std::shared_ptr<TosuSnapshot> full,compact;};
  static Publication prepare_publication(std::optional<TosuSnapshot> next){
    if(!next)return {};
    auto full=std::make_shared<TosuSnapshot>(std::move(*next));
    if(full->timing.empty()&&full->strain.empty())return {full,full};
    // Don't copy large graph arrays merely to throw them away.
    auto timing=std::move(full->timing);auto strain=std::move(full->strain);
    auto slim=std::make_shared<TosuSnapshot>(*full);
    full->timing=std::move(timing);full->strain=std::move(strain);
    return {std::move(full),std::move(slim)};
  }
  void publish_locked(Publication next,int64_t received,bool fresh_map){
    if(next.full){
      const auto& s=*next.full;
      const bool interrupted=!latest || s.transport!=latest->transport ||
        s.playing!=latest->playing || s.context!=latest->context ||
        s.art_key!=latest->art_key || s.mods!=latest->mods ||
        s.in_break!=latest->in_break || s.timing!=latest->timing ||
        bool(s.native)!=bool(latest->native) ||
        (s.native&&latest->native&&(s.native->session!=latest->native->session||
                                   s.native->paused!=latest->native->paused)) ||
        (s.map_time_ms&&latest->map_time_ms&&*s.map_time_ms<*latest->map_time_ms) ||
        (map_received_ms>=0&&received-map_received_ms>500);
      if(interrupted){++clock_epoch;map_received_ms=-1;}
      // A delta without a time field and an unchanged cached time never
      // extend clock freshness. Other fields can still update the HUD.
      if(s.playing&&fresh_map&&s.map_time_ms&&
         (!latest||!latest->map_time_ms||s.map_time_ms!=latest->map_time_ms))
        map_received_ms=received;
      if(!s.playing||!s.map_time_ms||s.in_break.value_or(false)||
         (s.native&&(s.native->paused||s.native->replay)))map_received_ms=-1;
      received_ms=received;
    }else{received_ms=map_received_ms=-1;++clock_epoch;}

    if(!next.full){latest.reset();compact.reset();status.phase=TelemetryPhase::Waiting;return;}
    ++status.accepted;consecutive=0;status.retry_ms=0;
    status.phase=next.full->transport==TelemetryTransport::Http?TelemetryPhase::Polling:TelemetryPhase::Streaming;
    if(!latest||(next.full->native&&(!latest->native||next.full->native->session!=latest->native->session)))continuity=++telemetry_epoch;
    next.full->continuity=continuity;next.compact->continuity=continuity;
    if(latest&&*latest==*next.full)++status.duplicates;
    else latest=std::move(next.full);
    if(!compact||*compact!=*next.compact)compact=std::move(next.compact);
  }
  void upgrade_locked(bool wants_map){
    // Keep the richer subscription until the last consumer leaves to
    // avoid repeated SC reconnects during property edits/scene changes.
    if(wants_map&&!map){
      map=true;
      if(provider==TelemetryProvider::StreamCompanion){++generation;latest.reset();compact.reset();status.phase=TelemetryPhase::Connecting;status.retry_ms=0;}
      cv.notify_all();
    }
  }
  void run(){
    CurlHandle curl(nullptr,curl_easy_cleanup);
    uint64_t curl_generation=0;bool probe_socket=true;
    std::unique_lock lock(mutex);
    while(!stopping){
      if(!clients){
        curl.reset();
        cv.wait(lock,[&]{return stopping||clients;});
        if(stopping)break;
      }
      const auto g=generation;auto include_map=map;
      if(provider==TelemetryProvider::StreamCompanion||probe_socket){++status.attempts;status.phase=TelemetryPhase::Connecting;status.retry_ms=0;}
      else{++status.attempts;if(!latest)status.phase=TelemetryPhase::Connecting;status.retry_ms=0;}
      lock.unlock();
      if(provider!=TelemetryProvider::Tosu){
        try{
          auto cancelled=[&]{std::lock_guard guard(mutex);return stopping||g!=generation||!clients;};
          auto publish=[&](auto next,int64_t received,bool fresh_map){
              auto publication=prepare_publication(std::move(next));
              std::lock_guard guard(mutex);
              if(g==generation&&clients&&!stopping)publish_locked(std::move(publication),received,fresh_map);
          };
          if(provider==TelemetryProvider::AppBridge)run_appbridge_session(cancelled,publish);
          else run_sc_session(port,include_map,cancelled,publish);
        }catch(...){}
        lock.lock();if(g==generation&&clients&&!stopping){latest.reset();compact.reset();++status.failures;}
      }else{
        if(curl_generation!=g){curl.reset();curl_generation=g;probe_socket=true;}
        if(probe_socket){
          probe_socket=false;curl.reset();
          try{
            run_tosu_session(port,
              [&]{std::lock_guard guard(mutex);return map;},
              [&]{std::lock_guard guard(mutex);return stopping||g!=generation||!clients;},
              [&](auto next,int64_t received,bool fresh_map){
                auto publication=prepare_publication(std::move(next));
                std::lock_guard guard(mutex);
                if(g==generation&&clients&&!stopping)publish_locked(std::move(publication),received,fresh_map);
              });
          }catch(...){}
          lock.lock();
          if(g==generation&&clients&&!stopping){latest.reset();compact.reset();++status.failures;++status.attempts;status.phase=TelemetryPhase::Connecting;}
          if(stopping||g!=generation||!clients)continue;
          // Map demand may have changed while the socket was connected.
          include_map=map;
          lock.unlock();
        }
        Publication publication;int64_t received=-1;bool fresh_map=true;
        try{
          if(!curl)curl=make_curl();
          publication=prepare_publication(fetch_with_handle(curl.get(),port,include_map,&received));
        }catch(...){publication={};}
        lock.lock();
        if(g==generation&&clients&&!stopping){
          // Retry the WebSocket only if HTTP stops working or a new
          // subscription begins; healthy legacy servers are not reprobed.
          if(!publication.full){probe_socket=true;++status.failures;}
          publish_locked(std::move(publication),received,fresh_map);
        }
      }
      if(stopping||g!=generation||!clients)continue;
      unsigned delay=200;
      if(!latest){
        consecutive=std::min(consecutive+1,4u);delay=telemetry_retry_ms(consecutive);
        status.phase=TelemetryPhase::Waiting;status.retry_ms=delay;
      }
      cv.wait_for(lock,std::chrono::milliseconds(delay),[&]{return stopping||g!=generation;});
    }
  }
};
class TelemetryRegistry {
  using Key=std::pair<TelemetryProvider,int>;
  std::mutex mutex;
  std::condition_variable cv;
  bool stopping=false;
  std::map<Key,std::shared_ptr<SharedTelemetry>> sessions;
  std::thread reaper;
public:
  TelemetryRegistry():reaper([this]{
    std::unique_lock lock(mutex);
    while(!stopping){
      cv.wait_for(lock,std::chrono::seconds(1),[&]{return stopping;});
      if(stopping)break;
      std::vector<std::shared_ptr<SharedTelemetry>> retired;
      for(auto it=sessions.begin();it!=sessions.end();){
        if(it->second.use_count()==1){retired.push_back(std::move(it->second));it=sessions.erase(it);}
        else ++it;
      }
      lock.unlock();retired.clear();lock.lock();
    }
  }){}
  ~TelemetryRegistry(){
    {std::lock_guard lock(mutex);stopping=true;cv.notify_all();}
    reaper.join();
  }
  std::shared_ptr<SharedTelemetry> acquire(TelemetryProvider provider,int port,bool map){
    std::lock_guard lock(mutex);
    auto key=Key{provider,port};
    auto it=sessions.find(key);
    if(it==sessions.end())it=sessions.emplace(key,std::make_shared<SharedTelemetry>(provider,port)).first;
    it->second->subscribe(map);
    return it->second;
  }
};
TelemetryRegistry& telemetry_registry(){static TelemetryRegistry registry;return registry;}
}
std::optional<TosuSnapshot> fetch_tosu(int port,bool include_map){
  if(port<1||port>65535)return {};
  auto curl=make_curl();return fetch_with_handle(curl.get(),port,include_map);
}
struct TosuPoller::Impl {
  mutable std::mutex mutex;
  std::shared_ptr<SharedTelemetry> session;
  bool include_map=false;
  int port=0;
  TelemetryProvider provider=TelemetryProvider::Tosu;
  ~Impl(){if(session)session->unsubscribe();}
};
TosuPoller::TosuPoller():impl(std::make_unique<Impl>()){}
TosuPoller::~TosuPoller()=default;
void TosuPoller::configure(bool enabled,int port,TelemetryProvider provider,bool include_map){
  std::lock_guard lock(impl->mutex);
  if(provider==TelemetryProvider::AppBridge)port=0;
  if(enabled&&impl->session&&impl->port==port&&impl->provider==provider){
    impl->include_map=include_map;
    impl->session->upgrade(include_map);return;
  }
  if(impl->session){impl->session->unsubscribe();impl->session.reset();}
  impl->include_map=include_map;impl->port=port;impl->provider=provider;
  if(enabled&&(provider==TelemetryProvider::AppBridge||(port>=1&&port<=65535))){
    // Preserve the no-throw configure contract at OBS callback boundaries.
    try{impl->session=telemetry_registry().acquire(provider,port,include_map);}catch(...){}
  }
}
std::shared_ptr<const TosuSnapshot> TosuPoller::shared_snapshot()const{
  std::lock_guard lock(impl->mutex);
  return impl->session?impl->session->snapshot(impl->include_map):nullptr;
}
TelemetryReceipt TosuPoller::receipt()const{
  std::lock_guard lock(impl->mutex);
  return impl->session?impl->session->receipt(impl->include_map):TelemetryReceipt{};
}
TelemetryHealth TosuPoller::health()const{
  std::lock_guard lock(impl->mutex);return impl->session?impl->session->health():TelemetryHealth{};
}
std::optional<TosuSnapshot> TosuPoller::snapshot()const{
  auto shared=shared_snapshot();if(!shared)return {};
  return *shared;
}
}
