#include "overlay_model.hpp"
#include "practice.hpp"
#include "input_clock.hpp"
#include <cmath>
#include <array>
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
int main() {
  Model m(2);
  m.edge(0, true, 100); m.edge(0, true, 110);
  m.edge(0, false, 120); m.edge(0, true, 130); m.edge(0, false, 131);
  m.edge(1, true, 150); m.edge(9, true, 155);
  check(m.total == 3 && m.keys[0].count == 2 && m.keys[1].count == 1, "rising edges, no repeat or invalid lane");
  m.advance(150, 500);
  check(m.kps() == 3 && m.peak == 3 && m.keys[0].trails.size() == 2, "subframe taps preserved");
  check(m.keys[0].trails[0].end == 120 && m.keys[1].down, "held durations");
  m.advance(1100, 500);
  check(m.kps() == 2 && m.peak == 3 && m.keys[0].trails.empty(), "exact rolling window and trail pruning");
  check(m.keys[1].trails.size() == 1, "held trail retained");
  m.release_all(1100); check(!m.keys[1].down, "release on suspension");
  m.reset(1100); check(m.total == 0 && m.peak == 0 && m.kps() == 0, "reset");
  m.seed(0, true); m.edge(0,true,1200); m.edge(0,false,1210); m.edge(0,true,1220);
  check(m.total == 1, "already-held input does not fabricate a press");
  auto keys = parse_bindings(" Z:Left , x:Right, Mouse1, , Z:duplicate, Mouse2 ");
  check(keys.size()==4 && keys[0].label=="Left" && keys[2].name=="Mouse1", "custom labels and deduplication");
  Model graph(1);
  graph.edge(0,true,1000);graph.edge(0,false,1001);
  graph.edge(0,true,1099);graph.edge(0,false,1099);
  graph.edge(0,true,1100);graph.edge(0,false,1101);
  graph.advance(1200,750);
  auto history=graph.rate_history(2);
  check(history.size()==21 && history[18]==0 && history[19]==2 && history[20]==3,"fixed 100ms history boundaries plus live point");
  std::array<uint64_t,301> scratch{};
  for(int seconds:{-5,1,2,17,30,100}){
    auto expected=graph.rate_history(seconds);
    auto written=graph.rate_history_into(seconds,scratch);
    check(written.size()==expected.size()&&std::equal(written.begin(),written.end(),expected.begin()),"caller buffer preserves graph samples and clamps");
  }
  std::array<uint64_t,10> small;small.fill(123);
  check(graph.rate_history_into(2,small).empty()&&small.front()==123&&small.back()==123,"insufficient scratch never writes");
  graph.advance(2099,750);check(graph.kps()==1,"last press remains before the exact boundary");
  graph.advance(2100,750);history=graph.rate_history(2);
  check(history[19]==3 && history.back()==0,"history expires on the correct boundary");
  check(graph.keys[0].released_at==1101 && graph.keys[0].pressed_at==1100,"animation edge timestamps");
  graph.advance(10000000,750);
  check(graph.rate_history(30).size()==301 && graph.buckets.size()<=311 && graph.rate_history(30).back()==0,"bounded long idle history");
  graph.reset(10000001);
  check(graph.buckets.empty() && graph.keys[0].released_at<0 && graph.keys[0].pressed_at<0,"reset clears graph and animation");
  Model peaks(1);
  auto tap=[&](Time t){peaks.edge(0,true,t);peaks.edge(0,false,t);};
  tap(1800);tap(1850);tap(1999);tap(2000);peaks.advance(2800,100);
  auto maxima=peaks.peak_history();
  check(maxima[298]==3&&maxima[299]==4,"per-second peak retained after short burst");
  peaks.advance(3000,100);maxima=peaks.peak_history();
  check(maxima[297]==3&&maxima[298]==4&&maxima[299]==0,"exact boundary and silent interval");
  tap(3900);peaks.advance(4000,100);maxima=peaks.peak_history();
  check(maxima[298]==1&&maxima[299]==1,"carryover without press in new second");
  peaks.advance(305000,100);maxima=peaks.peak_history();
  check(*std::max_element(maxima.begin(),maxima.end())==0&&peaks.peak_buckets.empty(),"five minute retention bounded");
  peaks.reset(306000);check(peaks.peak_buckets.empty(),"reset clears peak history");
  PracticeTracker practice;
  PracticeObservation menu{Activity::selection,"map-a","HD",0,1,0};
  practice.observe(menu,1000);
  auto playing=menu;playing.activity=Activity::playing;practice.observe(playing,1100);
  for(int i=0;i<31;++i)practice.press(i%2,1100+i*100);
  auto pv=practice.view();
  check(pv.session.presses==31&&pv.attempt.presses==31&&pv.attempt.peak3==30&&pv.attempt.switches==30&&pv.attempt.pairs==30,"three-second rate and observed alternation");
  auto results=playing;results.activity=Activity::results;results.mods.clear();results.mode=-1;practice.observe(results,4200);
  check(practice.view().best.peak3==30&&practice.view().completed==1,"results-observed same-map record");
  practice.observe(results,4300);check(practice.view().completed==1,"duplicate results do not record twice");
  practice.press(0,4400);check(practice.view().session.presses==32&&practice.view().attempt.presses==31,"menu input only affects session");
  practice.observe(playing,4500);practice.press(0,4600);
  check(practice.view().attempt.presses==1&&practice.view().session.presses==33&&practice.view().best.peak3==30,"new attempt resets only attempt");
  practice.observe({},4700);practice.observe(playing,4800);practice.press(1,4900);
  practice.observe(results,5000);
  check(practice.view().completed==1,"reconnect mid-play does not qualify for best");
  practice.observe(menu,5100);practice.observe(playing,5200);practice.press(0,5300);
  playing.time=1000;practice.observe(playing,5400);playing.time=100;practice.observe(playing,5500);
  check(practice.view().attempt.presses==0&&practice.view().session.presses==35,"rewind starts independent attempt");
  practice.press(0,5600);practice.press(1,5605);practice.press(1,5700);practice.press(0,6100);
  check(practice.view().attempt.pairs==1&&practice.view().attempt.switches==0,"chords and long gaps excluded from alternation");
  practice.gap();practice.observe(results,6200);
  check(practice.view().completed==1,"capture loss invalidates result eligibility");
  practice.reset();check(practice.view().session.presses==0&&practice.view().completed==0,"manual reset clears practice records");
  PracticeTracker distinct;
  distinct.observe(menu,1000);distinct.observe(playing,1100);
  distinct.press(0,1099);check(distinct.view().attempt.presses==0&&distinct.view().session.presses==1,"delayed edge predating observed attempt boundary stays session-only");
  distinct.press(0,1200);distinct.observe(results,1300);
  auto other=playing;other.mods="DT";distinct.observe(other,1400);distinct.press(1,1500);
  check(distinct.view().completed==0,"different mods have independent records");
  distinct.observe(results,1600); // omitted result mods use last observed attempt
  check(distinct.view().completed==1,"separate result record");
  distinct.observe(playing,1700);
  check(distinct.view().best.peak1==1&&distinct.view().completed==1,"previous record survives another mod combination");
  auto mismatch=results;mismatch.map="map-b";distinct.press(0,1800);distinct.observe(mismatch,1900);
  check(distinct.view().completed==1,"unrelated results do not qualify");

  PracticeTracker recovery;
  recovery.observe(menu,1000);recovery.observe(playing,1100);
  Model observed(2);
  std::vector<InputEvent> batch{{0,true,1200},{0,true,1201},{0,false,1202},
    {1,true,1210,true},{1,false,1220},{0,true,1230}};
  apply_events(observed,batch,[&](size_t lane,Time at,bool seed){
    if(seed)recovery.gap();else recovery.press(lane,at);
  });
  check(observed.total==2&&recovery.view().session.presses==2&&recovery.view().attempt.presses==2,"only accepted rising edges enter practice stats");
  check(recovery.view().session.peak1==1&&!recovery.view().eligible,"known recovery seed splits rate window and invalidates eligibility");
  recovery.observe(results,1300);
  check(recovery.view().completed==0,"recovered attempt does not create record");
  PracticeCounter oracle;
  std::vector<Time> stamps;
  for(int i=0;i<5000;++i){
    Time t=1000+i*3+i/17*100;
    stamps.push_back(t);oracle.press(i%4,t);
    auto count=[&](Time window){return uint64_t(stamps.end()-std::upper_bound(stamps.begin(),stamps.end(),t-window));};
    check(oracle.stats.peak1>=count(1000)&&oracle.stats.peak3>=count(3000),"rolling practice rate preserves every observed peak");
  }
  uint64_t one=0,three=0;
  for(auto it=stamps.begin();it!=stamps.end();++it){
    one=std::max(one,uint64_t(it+1-std::upper_bound(stamps.begin(),it+1,*it-1000)));
    three=std::max(three,uint64_t(it+1-std::upper_bound(stamps.begin(),it+1,*it-3000)));
  }
  check(oracle.stats.peak1==one&&oracle.stats.peak3==three,"rolling peaks match independent window oracle");
  Model drum_history(1);
  drum_history.edge(0,true,1000);drum_history.edge(0,false,1010);
  drum_history.edge(0,true,1060);
  auto strike_history=observed_strike(drum_history.keys[0]);
  check(strike_history.valid&&strike_history.prior==1000,"observed repeat has prior strike");
  drum_history.seed(0,true,1070);
  check(!observed_strike(drum_history.keys[0]).valid,"held recovery seed invalidates strike");
  drum_history.seed(0,false,1080);drum_history.edge(0,true,1090);
  strike_history=observed_strike(drum_history.keys[0]);
  check(strike_history.valid&&strike_history.prior==-1,"fresh observed strike after recovery has no inferred interval");
  drum_history.edge(0,false,1100);drum_history.seed(0,true,1110);
  check(!observed_strike(drum_history.keys[0]).valid,"seeded new hold never replays old strike");
  Model holds(2);
  holds.advance(1000,100);
  holds.edge(0,true,1000);holds.edge(1,true,1100);holds.edge(0,false,1600);
  holds.advance(1900,100);
  check(holds.keys[0].trails.empty() && holds.keys[0].holds.size()==1,"hold history independent of decorative trails");
  check(holds.keys[0].holds.front().start==1000 && holds.keys[0].holds.front().end==1600,"completed hold retains exact duration");
  check(holds.keys[1].holds.back().end==-1,"ongoing hold");
  holds.reset(2000);
  check(holds.keys[0].holds.empty() && holds.keys[1].holds.front().start==2000 && holds.total==0,"reset retains current held state without fabricating a press");
  holds.release_all(2300);holds.advance(15000,100);
  check(holds.keys[1].holds.empty(),"old hold history pruned");
  holds.seed(0,true,15000);
  check(holds.total==0 && holds.keys[0].holds.back().start==15000,"seeded hold begins at observation time");
  holds.seed(0,false,15100);
  check(holds.keys[0].holds.back().end==15100,"seed release closes history");
  InputClock clock;
  clock.calibrate(0xfffffff0u,1000);
  check(clock.map(4,1050)==1020,"source counter wraps without resetting epoch");
  check(clock.map(4,1000+0x100000000LL+50)==1020+0x100000000LL,"clock resolves long idle epochs");
  check(clock.map(20,1030)==1030,"future timestamps are bounded");
  clock.reset();check(clock.map(123,777)==777,"uncalibrated clock uses observation time");
  Model delayed(1);
  delayed.advance(1000,500);
  delayed.edge(0,true,993);delayed.edge(0,false,997);
  check(delayed.keys[0].holds.back().start==993&&delayed.keys[0].holds.back().end==997,"late delivery preserves pre-frame hold");
  delayed.advance(1016,500);delayed.edge(0,true,1011);delayed.edge(0,false,1014);
  check(delayed.keys[0].pressed_at==1011&&delayed.keys[0].released_at==1014,"render tick is not event timestamp floor");
  delayed.reset(1020);delayed.edge(0,true,1018);
  check(delayed.keys[0].pressed_at==1020,"reset boundary preserved");
  std::cout << "overlay model PASS\n";
}
