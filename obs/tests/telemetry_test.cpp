#include "tosu.hpp"
#include "http_fixture.hpp"
#include <chrono>
#include <cmath>
#include <cstdlib>
using namespace std::chrono_literals;
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){
  auto mode=parse_tosu(R"({"state":{"number":2},"play":{"mode":{"number":1}}})");
  check(mode&&mode->context==GameContext{Activity::playing,1},"tosu explicit gameplay mode");
  mode=parse_tosu(R"({"state":{"number":5},"settings":{"mode":{"number":2}}})");
  check(mode&&mode->context==GameContext{Activity::selection,2},"tosu selection mode");
  check(!parse_tosu(R"({"state":{"number":2.5}})"),"reject fractional status");
  auto t=parse_tosu(R"({"state":{"number":2,"name":"Playing"},"beatmap":{"title":"Test","artist":"Artist","time":{"live":500,"lastObject":2000},"stats":{"bpm":{"common":180}}},"play":{"accuracy":98.5,"combo":{"current":42},"pp":{"current":123.4},"unstableRate":90,"hitErrorArray":[-15,0,20]}})");
  check(t && t->playing && t->title=="Test" && t->combo==42 && t->accuracy==98.5 && t->errors.size()==3,"documented v2 payload");
  check(t->progress==.25 && t->errors[0]==-15 && t->errors[2]==20,"progress and signed errors");
  t=parse_tosu(R"({"state":{"number":0,"name":"Menu"},"play":{"hitErrorArray":[1]}})");
  check(t && !t->playing && t->errors.empty(),"menu never displays stale hit errors");
  check(!parse_tosu("oops") && !parse_tosu("{}") && !parse_tosu(R"({"state":{"number":"2"}})"),"invalid or incomplete payload");
  t=parse_tosu(R"({"state":{"number":2},"play":{"accuracy":"bad","hitErrorArray":[null,"1",100000,-50]}})");
  check(t && !t->accuracy && t->errors.size()==1 && t->errors[0]==-50,"missing or invalid fields stay absent");
  t=parse_tosu(R"({"state":{"number":2},"play":{"hits":{"0":2,"sliderBreaks":3}}})");
  check(t&&t->misses==2&&t->slider_breaks==3&&!t->in_break,"documented tosu judgment counters");
  t=parse_tosu(R"({"state":{"number":2},"play":{"hits":{"0":1.5,"sliderBreaks":-1}}})");
  check(t&&!t->misses&&!t->slider_breaks,"reject invalid counters");
  t=parse_tosu(R"({"state":{"number":2},"beatmap":{"isBreak":true,"stats":{"bpm":{"common":180,"realtime":240}}},"play":{"mods":{"name":"HDDT"}}})");
  check(t&&t->mods=="HDDT"&&t->in_break==true&&t->bpm==180,"documented mods and break state; common BPM preserved");
  t=parse_tosu(R"({"state":{"number":2},"beatmap":{"isBreak":false},"play":{"mods":{"name":""}}})");
  check(t&&t->in_break==false&&t->mods.empty(),"explicit false and empty mods");
  t=parse_tosu(R"({"state":{"number":2},"beatmap":{"isBreak":1},"play":{"mods":{"name":42}}})");
  check(t&&!t->in_break&&t->mods.empty(),"invalid fields stay absent");
  t=parse_tosu(R"({"state":{"number":0},"beatmap":{"isBreak":true},"play":{"mods":{"name":"HD"}}})");
  check(t&&!t->in_break&&t->mods.empty(),"nonplaying clears play metadata");
  t=parse_tosu(R"({"state":{"number":2},"beatmap":{"mapper":"Mapper","stats":{"stars":{"total":5.25},"maxCombo":900}},"play":{"score":123456,"combo":{"max":345},"hits":{"300":100,"100":3,"50":1,"geki":8,"katu":2,"0":4},"hitErrorArray":[-30,-10,10,30]}})");
  check(t&&t->score==123456&&t->best_combo==345&&t->map_combo==900&&t->stars==5.25&&t->mapper=="Mapper","map and score fields");
  check(t->hit300==100&&t->hit100==3&&t->hit50==1&&t->geki==8&&t->katu==2,"judgment counts");
  auto timing=hit_error_stats(t->errors);
  check(timing.count==4&&timing.early==2&&timing.late==2&&timing.center==0&&timing.mean==0&&std::abs(timing.deviation-std::sqrt(500.))<.0001,"signed timing population statistics");
  t=parse_tosu(R"({"state":{"number":2},"play":{"score":-1,"combo":{"max":1.5},"hits":{"300":"bad","100":-1,"50":0}}})");
  check(t&&!t->score&&!t->best_combo&&!t->hit300&&!t->hit100&&t->hit50==0,"invalid and explicit zero counters");
  t=parse_tosu(R"({"state":{"number":0},"play":{"score":99,"hits":{"300":42}}})");
  check(t&&!t->score&&!t->hit300,"no old gameplay in menu");
  check(hit_error_stats({}).count==0,"empty timing unavailable");
  check(telemetry_retry_ms(0)==1000&&telemetry_retry_ms(1)==1000&&telemetry_retry_ms(2)==2000&&telemetry_retry_ms(3)==4000&&telemetry_retry_ms(99)==8000,"bounded retry backoff");
  if(auto* port=std::getenv("JKPS_TOSU_TEST_PORT")){
    const int n=std::stoi(port);
    TosuPoller first,second;
    first.configure(true,n);second.configure(true,n);
    auto wait=[&](auto condition,const char* msg){
      for(int i=0;i<250;++i){if(condition())return;std::this_thread::sleep_for(20ms);}
      check(false,msg);
    };
    wait([&]{auto s=first.shared_snapshot();return s&&s->combo==42;},"websocket initial complete payload");
    auto retained=first.shared_snapshot();
    auto health=first.health();
    check(health.phase==TelemetryPhase::Streaming&&health.accepted>0&&health.attempts==1,"active socket health");
    check(second.health().attempts==health.attempts,"shared connection health");
    check(retained&&retained->transport==TelemetryTransport::WebSocket&&retained->strain.empty(),"native websocket compact publication");
    check(second.shared_snapshot()==retained,"one socket publication shared");
    std::this_thread::sleep_for(200ms);
    check(first.shared_snapshot()==retained,"identical socket frames preserve publication identity");
    check(first.health().duplicates>0&&first.health().accepted>health.accepted,"duplicate messages count as healthy observations");
    second.configure(true,n,TelemetryProvider::Tosu,true);
    wait([&]{auto s=second.shared_snapshot();return s&&!s->strain.empty();},"map detail upgrade without reconnect");
    check(first.shared_snapshot()==retained,"map upgrade retains unchanged compact publication");
    wait([&]{auto s=first.shared_snapshot();return s&&s->combo==43&&s->in_break==true;},"streamed full-state update");
    auto changed=first.shared_snapshot();
    check(changed->continuity==retained->continuity&&retained->combo==42,"same-session update and immutable prior state");
    wait([&]{auto s=first.shared_snapshot();return s&&s->combo==99&&s->transport==TelemetryTransport::Http;},"socket close falls back to HTTP");
    check(first.shared_snapshot()->continuity!=retained->continuity,"transport gap creates new continuity epoch");
    health=first.health();
    check(health.phase==TelemetryPhase::Polling&&health.failures>=1&&health.attempts>=2,"fallback health and attempts");
    auto fallback_full=second.shared_snapshot();
    check(fallback_full&&fallback_full->combo==99&&!fallback_full->strain.empty(),"first HTTP fallback retains upgraded map demand");
    second.configure(false,n);first.configure(false,n);
    check(!first.shared_snapshot()&&!second.shared_snapshot(),"detach clears transport readers");
    check(first.health().phase==TelemetryPhase::Disabled&&first.health().accepted==0,"detached diagnostics reset");
    std::cout<<"Tosu real websocket, map upgrade, deduplication and HTTP fallback PASS\n";
    return 0;
  }
  jkps_test::HttpFixture server(jkps_test::example);
  auto fetched=fetch_tosu(server.port);
  check(fetched && fetched->combo==42 && fetched->errors.size()==2,"actual HTTP request and response");
  TosuPoller poller;poller.configure(true,server.port);
  for(int i=0;i<50&&!poller.snapshot();++i)std::this_thread::sleep_for(20ms);
  check(poller.snapshot() && poller.snapshot()->accuracy==98.5,"background worker publishes real HTTP response");
  auto retained=poller.shared_snapshot();
  check(retained&&retained->combo==42,"immutable shared telemetry publication");
  const auto epoch=retained->continuity;
  const auto receipt=poller.receipt();
  check(receipt.snapshot==retained&&receipt.received_ms>=receipt.map_received_ms&&receipt.map_received_ms>=0,
    "receipt is atomic with semantic snapshot and records distinct map sample");
  std::this_thread::sleep_for(300ms);
  const auto duplicate_receipt=poller.receipt();
  check(duplicate_receipt.snapshot==retained&&duplicate_receipt.received_ms>=receipt.received_ms&&
    duplicate_receipt.map_received_ms<=receipt.map_received_ms,"duplicate packets never refresh map-time observation");
  check(epoch!=0,"published telemetry has a continuity epoch");
  server.set_body("invalid");
  for(int i=0;i<75&&poller.snapshot();++i)std::this_thread::sleep_for(20ms);
  check(!poller.receipt().snapshot&&poller.receipt().map_received_ms==-1,"gap clears timing receipt");
  check(!poller.shared_snapshot()&&retained->combo==42&&retained->continuity==epoch,"data gap retires current publication without mutating retained readers");
  check(poller.health().phase==TelemetryPhase::Waiting&&poller.health().retry_ms==1000,"first failed cycle uses one-second retry");
  for(int i=0;i<150&&poller.health().retry_ms<2000;++i)std::this_thread::sleep_for(20ms);
  check(poller.health().retry_ms==2000,"repeated real failures increase retry interval");
  server.set_body(jkps_test::example);
  for(int i=0;i<160&&!poller.snapshot();++i)std::this_thread::sleep_for(20ms);
  check(poller.snapshot()&&poller.snapshot()->continuity!=epoch,"recovery creates a new epoch even if no consumer observed the gap");
  check(poller.health().retry_ms==0&&poller.health().phase==TelemetryPhase::Polling,"recovery clears backoff");
  server.stop();
  for(int i=0;i<75&&poller.snapshot();++i)std::this_thread::sleep_for(20ms);
  check(!poller.snapshot(),"disconnect clears stale data");
  poller.configure(false,server.port);
  jkps_test::HttpFixture persistent(jkps_test::example,"",true);
  TosuPoller a,b,c;
  a.configure(true,persistent.port);
  for(int i=0;i<100&&persistent.requests<3;++i)std::this_thread::sleep_for(20ms);
  check(persistent.requests>=3&&persistent.connections==1&&persistent.socket_probes==1,"unsupported socket falls back to one persistent HTTP connection");
  b.configure(true,persistent.port);c.configure(true,persistent.port,TelemetryProvider::Tosu,true);
  for(int i=0;i<100&&(!b.snapshot()||!c.snapshot()||c.snapshot()->strain.empty());++i)std::this_thread::sleep_for(20ms);
  check(b.snapshot()&&c.snapshot()&&!c.snapshot()->strain.empty()&&b.snapshot()->strain.empty()&&b.snapshot()->continuity==c.snapshot()->continuity,"shared session supports individual map demand and continuity");
  bool same_publication=false;
  for(int i=0;i<20&&!same_publication;++i){
    auto first=a.shared_snapshot(),second=b.shared_snapshot(),full=c.shared_snapshot();
    same_publication=first&&first==second&&full&&full->continuity==first->continuity&&
      first->strain.empty()&&!full->strain.empty();
  }
  check(same_publication,"compact subscribers share one immutable publication, full subscriber retains map details");
  auto count=persistent.requests.load();
  std::this_thread::sleep_for(650ms);
  check(persistent.requests-count<=4&&persistent.connections==1&&persistent.socket_probes==1,"three consumers use one polling cadence; no repeated probes while HTTP is healthy");
  a.configure(false,persistent.port);c.configure(false,persistent.port);
  check(!a.snapshot()&&!c.snapshot()&&b.snapshot(),"disable one subscriber does not retire others");
  b.configure(false,persistent.port);
  std::this_thread::sleep_for(400ms);count=persistent.requests.load();
  std::this_thread::sleep_for(450ms);
  check(persistent.requests==count&&!b.snapshot(),"last subscriber stops polling");
  jkps_test::HttpFixture other(R"({"state":{"number":0}})");
  b.configure(true,other.port);
  check(!b.snapshot(),"endpoint change clears old snapshot");
  for(int i=0;i<100&&!b.snapshot();++i)std::this_thread::sleep_for(20ms);
  check(b.snapshot()&&!b.snapshot()->playing,"new endpoint cannot inherit prior gameplay");
  b.configure(false,other.port);
  std::cout<<"tosu v2 parsing and real loopback HTTP PASS\n";
}
