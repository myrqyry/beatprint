#include "stream_companion.hpp"
#include <iostream>
#include <cstdlib>
#include <chrono>
#include <thread>
#include <stdexcept>
using namespace jkps;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){
  ScTokens game;
  auto g=game.apply(R"({"osuIsRunning":1,"status":8,"gameMode":"Taiko"})");
  check(g&&g->context==GameContext{Activity::watching,1},"SC state and mode");
  g=game.apply(R"({"combo":3})");
  check(g&&g->context==GameContext{Activity::watching,1},"SC delta retains mode");
  check(!game.apply(R"({"osuIsRunning":0})"),"stopped game invalidates state");
  check(!game.apply(R"({"osuIsRunning":1})"),"restart waits for status");
  g=game.apply(R"({"status":32,"gameMode":"Mania"})");
  check(g&&g->context==GameContext{Activity::results,3},"fresh results");
  ScTokens split;
  check(!split.apply(R"({"titleRoman":"Split title","acc":97,"mapid":5})"),"initial delta waits for status");
  auto initial=split.apply(R"({"status":2,"combo":1})");
  check(initial && initial->title=="Split title" && initial->accuracy==97,"initial metadata before status is retained");
  check(!split.apply(R"({"status":"bad"})"),"invalid status invalidates session state");
  check(!split.apply(R"({"combo":2})"),"wait for a fresh valid status");
  initial=split.apply(R"({"status":1})");
  check(initial && !initial->playing && !initial->combo && initial->title.empty(),"invalid status clears old metadata");
  ScTokens clock;
  bool fresh=false;
  check(clock.apply(R"({"status":2,"time":10})",&fresh)&&fresh,"explicit time token establishes observation");
  check(clock.apply(R"({"combo":2})",&fresh)&&!fresh,"cached time is not a new observation");
  check(clock.apply(R"({"time":"bad"})",&fresh)&&!fresh,"malformed time never refreshes");
  ScTokens tokens;
  check(!tokens.apply(R"({"combo":9})"),"wait for initial status");
  auto t=tokens.apply(R"({"status":2,"mapid":12,"titleRoman":"Song","artistRoman":"Artist","acc":98.5,"combo":42,"ppIfMapEndsNow":123,"unstableRate":90,"hitErrors":[-20,15],"time":10,"totaltime":40000,"currentBpm":180,"mods":"HD"})");
  check(t && t->playing && t->title=="Song" && t->accuracy==98.5 && t->progress==.25 && t->errors.size()==2 && t->mods=="HD","initial token snapshot");
  t=tokens.apply(R"({"combo":43,"hitErrors":[-20,15,0]})");
  check(t && t->combo==43 && t->title=="Song" && t->accuracy==98.5 && t->errors.size()==3,"delta cache");
  t=tokens.apply(R"({"miss":2,"sliderBreaks":1,"isBreakTime":1})");
  check(t&&t->misses==2&&t->slider_breaks==1&&t->in_break==true,"documented SC reaction tokens");
  t=tokens.apply(R"({"c300":100,"c100":3,"c50":1,"geki":8,"katsu":2,"score":123456,"currentMaxCombo":345})");
  check(t&&t->hit300==100&&t->hit100==3&&t->hit50==1&&t->geki==8&&t->katu==2&&t->score==123456&&t->best_combo==345,"SC documented score and judgments");
  t=tokens.apply(R"({"c100":4,"score":123999})");
  check(t&&t->hit300==100&&t->hit100==4&&t->score==123999,"SC counters merge deltas");
  t=tokens.apply(R"({"isBreakTime":false})");
  check(t&&t->misses==2&&t->in_break==false,"SC delta retains counters");
  t=tokens.apply(R"({"status":1})");
  check(t && !t->playing && !t->combo && t->errors.empty()&&!t->misses&&!t->slider_breaks&&!t->in_break&&!t->score&&!t->hit300&&!t->best_combo,"menu clears play values");
  t=tokens.apply(R"({"status":2,"time":0})");
  check(t && t->playing && !t->accuracy && t->errors.empty(),"new play does not reuse old metrics");
  t=tokens.apply(R"({"combo":100,"time":20,"hitErrors":[20]})");
  t=tokens.apply(R"({"time":1,"combo":1})");
  check(t && t->combo==1 && t->errors.empty(),"retry clears old errors");
  t=tokens.apply(R"({"mapid":13,"time":0})");
  check(t && t->title=="Song" && !t->combo && t->progress==0,"map transition clears play but retains unchanged metadata");
  t=tokens.apply(R"({"acc":99,"hitErrors":[null,"bad",999999,-14]})");
  check(t && t->accuracy==99 && t->errors.size()==1 && t->errors[0]==-14,"reject malformed fields");
  check(!tokens.apply("not json"),"invalid message");
  if(auto* port=std::getenv("JKPS_SC_TEST_PORT")){
    using namespace std::chrono_literals;
    TosuPoller poller,second;
    poller.configure(true,std::stoi(port),TelemetryProvider::StreamCompanion);
    second.configure(true,std::stoi(port),TelemetryProvider::StreamCompanion);
    bool merged=false;
    for(int i=0;i<80;++i){
      auto next=poller.snapshot();
      if(next && next->combo==43 && next->title=="Fixture song" && next->errors.size()==2){merged=true;break;}
      std::this_thread::sleep_for(25ms);
    }
    check(merged,"real token subscription and delta merge");
    auto shared=second.snapshot();
    check(shared&&shared->combo==43&&shared->title=="Fixture song"&&shared->misses==1&&shared->slider_breaks==2&&shared->in_break==true&&shared->score==123999&&shared->hit300==41&&shared->hit100==2&&shared->best_combo==43&&shared->mapper=="Fixture mapper"&&shared->stars==5.25&&shared->map_combo==500,"two consumers receive same WebSocket delta");
    second.configure(false,std::stoi(port),TelemetryProvider::StreamCompanion);
    check(!second.snapshot()&&poller.snapshot(),"detach one SC consumer without disconnecting other");
    for(int i=0;i<150 && poller.snapshot();++i)std::this_thread::sleep_for(25ms);
    check(!poller.snapshot(),"WebSocket EOF clears telemetry");
    poller.configure(false,std::stoi(port),TelemetryProvider::StreamCompanion);
  }
  std::cout<<"SC delta, status, retry, map and invalid field checks PASS\n";
}
