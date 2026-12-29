#include "appbridge_telemetry.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstring>
using namespace jkps;
using namespace std::chrono_literals;
namespace fs=std::filesystem;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
QJsonObject sample(int sequence=1,QString mode="groovecoaster",QString session=QString(32,'a')){
  return {{"version",1},{"session",session},{"mode",mode},{"sequence",sequence},{"source_ns",sequence*100},
    {"score",123456},{"combo",23},{"input_mask",3},{"judged_count",25},{"miss_count",2},
    {"map_time_ms",1234.5},{"accuracy",.96},{"health",.8},{"beat",.5},{"phase",.25},{"energy",.4},
    {"bass",.5},{"mids",.6},{"highs",.7},{"onset",.8},{"replay",false},{"paused",false},
    {"fever",true},{"kiai",true},{"has_audio",true}};
}
std::string json(const QJsonObject& obj){return QJsonDocument(obj).toJson(QJsonDocument::Compact).toStdString();}
template<class F> void wait(F predicate,const char* label){
  for(int i=0;i<250;++i){if(predicate())return;std::this_thread::sleep_for(20ms);}throw std::runtime_error(label);
}
int main(){
  auto t=parse_appbridge(json(sample()));
  check(t&&t->native&&t->context==GameContext{Activity::playing,4},"Groove Coaster native identity");
  check(t->accuracy==96&&t->score==123456&&t->combo==23&&t->misses==2&&t->map_time_ms==1234.5,"actual fields");
  check(!t->pp&&!t->ur&&!t->progress&&t->art_key.empty()&&t->native->input_mask==3&&t->native->judged_count==25&&t->native->fever,"no inferred fields");
  auto md=sample(1,"musicdiver");md["input_mask"]=255;md["replay"]=true;md["paused"]=true;md["fever"]=false;
  t=parse_appbridge(json(md));check(t&&t->playing&&t->context==GameContext{Activity::watching,5}&&t->native->paused,"Music Diver watching and pause");
  for(auto key:{"version","session","mode","sequence","source_ns","accuracy","map_time_ms","replay","input_mask","judged_count","miss_count","has_audio"}){
    auto bad=sample();bad.remove(key);check(!parse_appbridge(json(bad)),"missing field rejected");
  }
  for(auto [key,value]:{std::pair<const char*,QJsonValue>{"sequence",0},{"score",-1},{"combo",1.5},{"input_mask",4},{"miss_count",26},{"accuracy",1.1},{"replay",1},{"source_ns",true}}){
    auto bad=sample();bad[key]=value;check(!parse_appbridge(json(bad)),"invalid type or range rejected");
  }
  check(!parse_appbridge(std::string(4097,' ')),"oversize rejected");
  // Previously captured from the real custom-ruleset PlayerTestScene
  // Autoplay fixtures; only random session IDs and clock origins normalized.
  QFile fixture(QStringLiteral(JKPS_TEST_ASSETS "/appbridge-player-fixtures.json"));
  check(fixture.open(QIODevice::ReadOnly),"actual player fixture available");
  const auto runs=QJsonDocument::fromJson(fixture.readAll()).array();
  check(runs.size()==2,"both rulesets represented");
  for(int i=0;i<2;++i){
    const auto packets=runs.at(i).toArray();check(packets.size()>=5,"player packet observations");
    uint64_t seq=0;bool input=false,kiai=false;
    for(const auto& packet:packets){
      auto observed=parse_appbridge(json(packet.toObject()));
      check(observed&&observed->native&&observed->context==GameContext{Activity::watching,i+4}&&observed->native->sequence>seq,"actual native player packet accepted");
      seq=observed->native->sequence;input|=observed->native->input_mask!=0;kiai|=observed->native->kiai;
    }
    auto final=parse_appbridge(json(packets.last().toObject()));
    check(final&&final->score==1000000&&final->accuracy==100&&final->misses==0&&final->native->judged_count==(i==0?10:4)&&input&&kiai,"real player final score and observed input/effects");
  }
  char tmp[]="/tmp/jkps-rhythm-XXXXXX";check(mkdtemp(tmp)!=nullptr,"private directory");
  struct Cleanup {fs::path path;~Cleanup(){std::error_code error;fs::remove_all(path,error);}} cleanup{tmp};
  check(setenv("XDG_RUNTIME_DIR",tmp,1)==0,"isolated runtime");
  const auto path=cleanup.path/"appbridge-rhythm-v1.sock";
  sockaddr_un address{};address.sun_family=AF_UNIX;std::strcpy(address.sun_path,path.c_str());
  int sender=::socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);check(sender>=0,"sender");
  auto send=[&](std::string data){check(sendto(sender,data.data(),data.size(),0,reinterpret_cast<sockaddr*>(&address),sizeof(address))==ssize_t(data.size()),"send datagram");};
  // Existing receiver must not be replaced.
  int occupied=::socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);
  check(occupied>=0&&::bind(occupied,reinterpret_cast<sockaddr*>(&address),sizeof(address))==0,"existing receiver");
  TosuPoller first,second;
  first.configure(true,0,TelemetryProvider::AppBridge);
  wait([&]{return first.health().failures>0;},"occupied endpoint fails");
  check(fs::is_socket(path)&&!first.snapshot(),"refuse occupied receiver");
  ::close(occupied);fs::remove(path);
  wait([&]{return fs::is_socket(path);},"bind after existing receiver goes away");
  struct stat st{};check(lstat(path.c_str(),&st)==0&&(st.st_mode&0777)==0600,"socket mode");
  // Port is intentionally ignored: both subscribers share one socket.
  second.configure(true,12345,TelemetryProvider::AppBridge,true);
  send(json(sample()));
  wait([&]{return first.snapshot()&&second.snapshot();},"both receive real datagram");
  const auto initial=first.snapshot()->continuity;
  const auto receipt=first.receipt();
  check(receipt.snapshot==first.shared_snapshot()&&receipt.map_received_ms>=0,"native datagram receipt");

  send(json(sample()));auto old=sample(2);old["source_ns"]=1;send(json(old));
  send(std::string(4097,' '));
  auto rewind=sample(3);rewind["map_time_ms"]=-100;send(json(rewind));
  wait([&]{auto s=second.snapshot();return s&&s->map_time_ms==-100;},"rewind accepted");
  check(second.snapshot()->continuity==initial,"same session continuity");
  check(second.receipt().clock_epoch!=receipt.clock_epoch,"rewind invalidates clock without changing native session");
  auto other=sample(1,"musicdiver",QString(32,'b'));other["fever"]=false;send(json(other));
  std::this_thread::sleep_for(100ms);
  check(first.snapshot()->context.mode==4,"active session cannot be displaced");
  first.configure(false,0,TelemetryProvider::AppBridge);
  check(!first.snapshot()&&second.snapshot(),"detach without interrupting shared receiver");
  wait([&]{return !second.snapshot();},"stale snapshot expires");
  send(json(sample()));std::this_thread::sleep_for(100ms);
  check(!second.snapshot(),"stale sequence cannot resurrect expired session");
  send(json(other));wait([&]{auto s=second.snapshot();return s&&s->context.mode==5;},"new session selected after expiry");
  check(second.snapshot()->continuity!=initial,"new continuity");
  second.configure(false,12345,TelemetryProvider::AppBridge);
  wait([&]{return !fs::exists(path);},"final unsubscribe removes socket");
  ::close(sender);
  // An insecure runtime directory must never be used.
  check(chmod(tmp,0755)==0,"make insecure directory");
  first.configure(true,0,TelemetryProvider::AppBridge);
  wait([&]{return first.health().failures>0;},"reject nonprivate directory");
  check(!fs::exists(path),"no socket in insecure directory");
  first.configure(false,0,TelemetryProvider::AppBridge);
  std::cout<<"AppBridge strict parser, shared socket, expiry and ownership PASS\n";
}
