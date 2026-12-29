#include "clock_bridge.hpp"
#include "overlay_model.hpp"
#include "practice.hpp"
#include <stdexcept>
#include <iostream>
using namespace jkps;
void check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
int main(){
  ClockBridge bridge;Model m(2);PracticeTracker practice;
  ClockBounds max_age;
  check(max_age.observe(1,true,1001,ClockObservation{0,-1,1001}),"maximum UI bound plus quantization accepted");
  check(!max_age.observe(1,true,1002,ClockObservation{1,-1,1002}),"out-of-contract bracket rejected");
  const auto policy=AnalyticsPolicy{};
  for(int i=0;i<80;++i){
    const auto t=1000+(i*125+1)/2;
    m.edge(i%2,true,t);m.edge(i%2,false,t+15);practice.press(i%2,t);
  }
  m.advance(6000,500);
  const auto raw=m.analytics_summary();const auto total=m.total;
  const auto press_count=practice.view().session.presses;
  auto s=std::make_shared<TosuSnapshot>();s->playing=true;s->context.activity=Activity::playing;
  s->transport=TelemetryTransport::StreamCompanion;
  s->timing={{0,375},{7500,500}};
  // Provider reports already rate-adjusted BPM; it must not be multiplied again.
  s->bpm=240;
  s->map_time_ms=0;
  auto result=bridge.view({s,1002,1002,1},1002,true,0,4,m.rhythm,m.keys.size(),policy);
  check(result.state==ChartClockState::NoAgeBound&&!result.rate&&!result.beat_ms&&result.tick_count==0,"unknown delay abstains");
  // 1.5x map time, +/-2 ms conditional bracket on localhost reception.
  for(int i=0;i<21;++i){
    auto t=1000+i*200;
    s->map_time_ms=(t-1000)*1.5;
    result=bridge.view({s,t+2,t+2,2},t+2,true,4,4,m.rhythm,m.keys.size(),policy);
  }
  check(result.rate&&result.rate->lo<=1.5&&result.rate->hi>=1.5,"rate estimate");
  check(result.beat_ms&&result.beat_ms->lo<=250&&result.beat_ms->hi>=250,"240 BPM once only");
  check(result.begin>=1002&&result.end<5002&&result.rhythm.presses>0&&result.tick_count>0,"covered chart grouping and grid");
  check(result.policy.chord_ms==10&&result.policy.stream_gap_ms==72,"DT-aware threshold scaling");
  check(result.grid_offset_ms&&result.grid_offset_ms->hi-result.grid_offset_ms->lo<=20,"bounded grid offset");
  const auto septuplet=bridge.view({s,5002,5002,2},5002,true,4,7,m.rhythm,m.keys.size(),policy);
  check(septuplet.policy.stream_gap_ms==41&&policy.stream_gap_ms==250,"chart-only septuplet gap below 50ms leaves raw policy unchanged");
  check(result.reported_bpm==240,"provider BPM retained separately");
  check(m.total==total&&m.analytics_summary().rhythm==raw.rhythm&&m.analytics_summary().rate.rolling==raw.rate.rolling&&
        m.hold_summary(0).occupied==raw.holds[0].occupied&&practice.view().session.presses==press_count,"physical analytics invariant");
  // Same receipt must not retrain the clock, even when different HUDs consume it.
  const auto duplicate=bridge.view({s,5003,5002,2},5003,true,4,4,m.rhythm,m.keys.size(),policy);
  check(duplicate.rate==result.rate,"receipt deduplication");
  check(bridge.view({s,5003,5002,2},5503,true,4,4,m.rhythm,m.keys.size(),policy).state==ChartClockState::Waiting,"stale data invalidates");
  // New segment, no retroactive retiming of old taps.
  for(int i=0;i<11;++i){
    auto t=5200+i*200;s->map_time_ms=(t-1000)*1.5;
    result=bridge.view({s,t+2,t+2,3},t+2,true,4,4,m.rhythm,m.keys.size(),policy);
  }
  check(result.beat_ms&&result.beat_ms->lo<=500./1.5&&result.beat_ms->hi>=500./1.5,"new beat period");
  check(result.begin>=6000&&result.rhythm.presses==0,"new segment excludes past chart taps");
  s->in_break=true;
  check(bridge.view({s,7402,7402,4},7402,true,4,4,m.rhythm,m.keys.size(),policy).state==ChartClockState::Waiting,"break abstains");
  s->in_break=false;s->timing.clear();s->transport=TelemetryTransport::WebSocket;
  for(int i=0;i<11;++i){auto t=7600+i*200;s->map_time_ms=t;result=bridge.view({s,t+2,t+2,5},t+2,true,4,4,m.rhythm,m.keys.size(),policy);}
  check(result.state==ChartClockState::RateOnly&&result.reported_bpm&&!result.beat_ms&&!result.grid_offset_ms&&!result.tick_count,"BPM alone never invents phase");
  s->timing={{100000,375}};
  result=bridge.view({s,9603,9602,5},9603,true,4,4,m.rhythm,m.keys.size(),policy);
  check(!result.tick_count&&!result.beat_ms,"no phase before first timing point");
  bridge.capture_gap(9604);
  check(bridge.view({s,9603,9602,5},9604,true,4,4,m.rhythm,m.keys.size(),policy).state==ChartClockState::Waiting,"capture gap retires earlier receipt");
  check(bridge.view({},9604,true,4,4,m.rhythm,m.keys.size(),policy).state==ChartClockState::Waiting,"no provider");
  check(bridge.view({},9604,false,4,4,m.rhythm,m.keys.size(),policy).state==ChartClockState::Off,"opt out");
  std::cout<<"Chart clock conditional rate, tempo, grid, state invalidation and physical isolation PASS\n";
}
