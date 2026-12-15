#include "game_presets.hpp"
#include "layout.hpp"
#include "trail_fx.hpp"
#include "animation.hpp"
#include <set>
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(){
  std::set<std::string> ids;
  for(const auto& p:game_presets){
    check(ids.insert(p.id).second,"unique preset ID");
    auto keys=parse_bindings(p.keys);
    check(!keys.empty()&&keys.size()==p.inputs,"distinct bindings, no accidental deduplication");
    auto layout=make_layout(keys.size(),p.columns,p.positions);
    check(!layout.invalid&&layout.slots.size()==keys.size(),"valid collision-free layout");
    auto colors=parse_colors(p.colors);
    check(colors.size()==keys.size()&&std::all_of(colors.begin(),colors.end(),[](auto c){return c.has_value();}),"valid color for every input");
    check(p.width>=40&&p.width<=160&&p.height>=40&&p.height<=140,"supported key dimensions");
    check(find_game_preset(p.id)==&p,"preset lookup");
    check(valid_trail_fx(p.trail_fx) && press_pulse_animation(p.animation),"catalog uses valid press animation and trail style");
  }
  check(game_presets.size()>=10,"varied game catalog");
  auto usc=find_game_preset("usc");
  check(usc&&usc->inputs==10&&usc->holds,"USC buttons, effects and lasers");
  auto guitar=find_game_preset("clone_hero");
  check(guitar&&guitar->inputs==9&&guitar->holds,"guitar frets, strum and special controls");
  auto pump=find_game_preset("pump_double");
  check(pump&&pump->inputs==10&&make_layout(10,pump->columns,pump->positions).rows==3,"double dance pad");
  check(!find_game_preset("not-real"),"unknown preset");
  std::cout<<game_presets.size()<<" rhythm game presets PASS\n";
}
