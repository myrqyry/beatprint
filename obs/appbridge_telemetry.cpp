#include "appbridge_telemetry.hpp"
#include "input_clock.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <list>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
namespace jkps {
std::optional<TosuSnapshot> parse_appbridge(std::string_view json){
  if(json.empty()||json.size()>4096)return {};
  QJsonParseError error;
  auto doc=QJsonDocument::fromJson(QByteArray(json.data(),qsizetype(json.size())),&error);
  if(error.error!=QJsonParseError::NoError||!doc.isObject())return {};
  auto root=doc.object();
  auto integer=[&](const char* key)->std::optional<qint64>{
    auto value=root.value(key);
    if(!value.isDouble())return {};
    auto n=value.toInteger(-1);return n>=0?std::optional<qint64>(n):std::nullopt;
  };
  auto number=[&](const char* key,bool normalized)->std::optional<double>{
    auto value=root.value(key);if(!value.isDouble())return {};
    const double n=value.toDouble();
    if(!std::isfinite(n)||(normalized&&(n<0||n>1)))return {};
    return n;
  };
  if(integer("version")!=1)return {};
  auto session=root.value("session").toString().toStdString();
  if(session.size()!=32||session.find_first_not_of("0123456789abcdef")!=std::string::npos)return {};
  auto mode=root.value("mode").toString();
  const int ruleset=mode=="groovecoaster"?4:mode=="musicdiver"?5:-1;
  if(ruleset<0)return {};
  const auto seq=integer("sequence"),source=integer("source_ns"),score=integer("score"),
       combo=integer("combo"),mask=integer("input_mask"),judged=integer("judged_count"),miss=integer("miss_count");
  if(!seq||!*seq||!source||!*source||!score||!combo||!mask||!judged||!miss||
     *mask>(ruleset==4?3:255)||*miss>*judged)return {};
  const auto time=number("map_time_ms",false),accuracy=number("accuracy",true),health=number("health",true),
       beat=number("beat",true),phase=number("phase",true),energy=number("energy",true),
       bass=number("bass",true),mids=number("mids",true),highs=number("highs",true),onset=number("onset",true);
  if(!time||!accuracy||!health||!beat||!phase||!energy||!bass||!mids||!highs||!onset)return {};
  for(auto key:{"replay","paused","fever","kiai","has_audio"})if(!root.value(key).isBool())return {};
  const bool replay=root.value("replay").toBool();
  TosuSnapshot s;s.transport=TelemetryTransport::AppBridge;s.playing=true;
  s.context={replay?Activity::watching:Activity::playing,ruleset};
  s.score=double(*score);s.combo=double(*combo);s.misses=double(*miss);
  s.accuracy=*accuracy*100.;s.map_time_ms=*time;
  s.native=NativeRhythm{std::move(session),uint64_t(*seq),uint64_t(*source),uint64_t(*mask),uint64_t(*judged),
    *health,*beat,*phase,*energy,*bass,*mids,*highs,*onset,
    replay,root.value("paused").toBool(),root.value("fever").toBool(),root.value("kiai").toBool(),root.value("has_audio").toBool()};
  return s;
}
namespace {
using Clock=std::chrono::steady_clock;
struct Endpoint {
  int fd=-1;
  std::string path;
  struct stat identity{};
  bool owns=false;
  ~Endpoint(){
    if(fd>=0)::close(fd);
    struct stat current{};
    if(owns&&lstat(path.c_str(),&current)==0&&current.st_dev==identity.st_dev&&current.st_ino==identity.st_ino)
      ::unlink(path.c_str());
  }
  bool open(){
    const char* root=std::getenv("XDG_RUNTIME_DIR");struct stat directory{};
    if(!root||root[0]!='/'||lstat(root,&directory)!=0||!S_ISDIR(directory.st_mode)||
       directory.st_uid!=geteuid()||(directory.st_mode&0077))return false;
    path=std::string(root)+"/appbridge-rhythm-v1.sock";
    sockaddr_un address{};address.sun_family=AF_UNIX;
    if(path.size()>=sizeof(address.sun_path))return false;
    std::memcpy(address.sun_path,path.c_str(),path.size()+1);
    fd=::socket(AF_UNIX,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,0);
    if(fd<0||::bind(fd,reinterpret_cast<sockaddr*>(&address),sizeof(address))!=0)return false;
    if(lstat(path.c_str(),&identity)!=0||!S_ISSOCK(identity.st_mode)||identity.st_uid!=geteuid())return false;
    owns=true;
    return ::chmod(path.c_str(),0600)==0;
  }
};
struct Seen {std::string session;int mode;uint64_t seq,source;};
}
void run_appbridge_session(const std::function<bool()>& cancelled,
                  const TelemetryPublish& publish){
  Endpoint endpoint;if(!endpoint.open())return;
  std::list<Seen> seen;std::string active;
  auto last=Clock::now();publish({},-1,false);
  while(!cancelled()){
    auto now=Clock::now();
    if(!active.empty()&&now-last>=std::chrono::milliseconds(1500)){active.clear();publish({},-1,false);}
    pollfd descriptor{endpoint.fd,POLLIN,0};
    const int ready=::poll(&descriptor,1,100);
    if(ready<0){if(errno==EINTR)continue;return;}
    if(!ready)continue;
    if(!(descriptor.revents&POLLIN))return;
    char buffer[4097];
    const auto size=::recv(endpoint.fd,buffer,sizeof(buffer),MSG_DONTWAIT);
    if(size<0){if(errno==EINTR||errno==EAGAIN||errno==EWOULDBLOCK)continue;return;}
    const auto received=input_clock_ms();
    auto next=parse_appbridge(std::string_view(buffer,size_t(size)));if(!next)continue;
    const auto& native=*next->native;
    auto previous=std::find_if(seen.begin(),seen.end(),[&](const Seen& s){return s.session==native.session;});
    if(previous!=seen.end()&&(previous->mode!=next->context.mode||native.sequence<=previous->seq||native.source_ns<previous->source))continue;
    // Don't mix two simultaneously active producers or replay old messages.
    // Rejected competing sessions do not evict the active sequence history.
    if(!active.empty()&&native.session!=active)continue;
    if(previous!=seen.end())seen.erase(previous);
    seen.push_back({native.session,next->context.mode,native.sequence,native.source_ns});
    if(seen.size()>32)seen.pop_front();
    active=native.session;last=Clock::now();publish(std::move(next),received,true);
  }
}
}
