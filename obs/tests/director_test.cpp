#include "director_policy.hpp"
#include <stdexcept>
#include <iostream>
using namespace jkps;
void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
int main(){
  check(tosu_activity(2)==Activity::playing && tosu_activity(5)==Activity::selection && tosu_activity(7)==Activity::results,"tosu mapped states");
  check(tosu_activity(3)==Activity::unknown && tosu_activity(10)==Activity::unknown,"unsafe unknown states");
  check(sc_activity(8)==Activity::watching&&sc_activity(4)==Activity::unknown&&sc_activity(32)==Activity::results,"SC flags");
  check(parse_mode("CatchTheBeat")==2&&parse_mode("Mania")==3&&parse_mode("bad")==-1,"SC modes");
  DirectorPolicy p;
  GameContext play{Activity::playing,1},menu{Activity::selection,1};
  check(!p.observe(play,"A",1000,250,true),"debounce first state");
  check(!p.observe(play,"A",1249,250,true),"not early");
  check(p.observe(play,"A",1250,250,true)==play,"stable state fires");
  p.expect_scene("B");
  check(!p.observe(play,"B",1300,250,true),"own scene change not override");
  check(!p.observe(play,"C",1400,250,true),"manual override no fight");
  check(!p.observe({},"C",1500,250,true),"disconnect no switch");
  check(!p.observe(play,"C",1600,250,true),"reconnect keeps manual override");
  check(!p.observe(play,"C",1900,250,true),"no repeated switching");
  check(!p.observe(menu,"C",2000,250,true),"new state waits");
  check(p.observe(menu,"C",2250,250,true)==menu,"next state resumes");
  p.reset();
  check(!p.observe(play,"A",0,250,true),"pending");
  check(!p.observe({},"A",100,250,true),"unknown cancels pending");
  check(!p.observe(play,"A",300,250,true),"reconnect needs fresh delay");
  check(!p.observe(play,"D",400,250,true),"manual switch cancels pending");
  check(!p.observe(play,"D",700,250,true),"manual wins");
  std::vector<DirectorRule> rules{{Activity::playing,-1,"generic"},{Activity::playing,1,"taiko"}};
  check(select_rule(rules,play)->scene=="taiko"&&select_rule(rules,{Activity::playing,3})->scene=="generic","specific rule precedence");
  check(append_scene_rule(rules,Activity::playing,4,"groove")&&append_scene_rule(rules,Activity::watching,5,"diver replay"),"native ruleset rules accepted");
  check(select_rule(rules,{Activity::playing,4})->scene=="groove"&&select_rule(rules,{Activity::watching,5})->scene=="diver replay","native rule identity is distinct");
  check(!append_scene_rule(rules,Activity::playing,6,"invalid"),"unknown mode rejected");
  check(!select_rule(rules,{Activity::unknown,-1}),"no unknown rule");
  std::vector<DirectorRule> setup{{Activity::playing,-1,"existing"}};
  check(!append_scene_rule(setup,Activity::playing,-1,"replacement"),"quick setup preserves existing rules");
  check(append_scene_rule(setup,Activity::selection,-1,"menu"),"quick setup adds missing rule");
  check(!append_scene_rule(setup,Activity::unknown,-1,"invalid")&&!append_scene_rule(setup,Activity::menu,-1,""),"quick setup rejects invalid target");
  check(setup.size()==2&&setup.front().scene=="existing","existing rule untouched");
  StableObservation observations;
  check(!observations.observe(play,0,250),"observation delayed");
  check(!observations.observe(menu,100,250),"transient observation never published");
  check(observations.observe(menu,350,250)==menu,"stable observation published");
  check(!observations.observe(menu,400,250),"repeat not published");
  check(observations.observe({},450,250)==GameContext{},"disconnect immediate");
  check(!observations.observe(menu,500,250),"reconnect debounce");
  check(observations.observe(menu,750,250)==menu,"stable reconnect published");
  std::cout<<"state maps, debounce, override, disconnect and mode precedence PASS\n";
}
