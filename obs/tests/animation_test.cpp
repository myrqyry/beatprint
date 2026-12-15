#include "animation.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){
  Key k;
  check(animation_state(k,1000,200,"spring").scale==1,"idle neutral");
  k.down=true;k.pressed_at=1000;
  check(animation_state(k,1000,200,"compress").scale==1,"press starts at rest");
  auto held=animation_state(k,1200,200,"compress");
  check(held.scale<.9 && held.scale>.8,"held compression");
  k.down=false;k.released_at=1050;
  auto before=animation_state(k,1049,200,"compress").scale;
  auto after=animation_state(k,1050,200,"compress").scale;
  check(std::abs(before-after)<.003,"quick release starts at current scale");
  check(animation_state(k,1250,200,"compress").scale==1,"release settles");
  auto spring=animation_state(k,1100,200,"spring");
  check(spring.scale>1 && spring.scale<1.1,"spring overshoot");
  auto ripple=animation_state(k,1100,200,"ripple");
  check(ripple.ring_alpha>0 && ripple.ring_progress>.4 && ripple.ring_progress<.6,"subframe press still makes ripple");
  check(animation_state(k,1200,200,"ripple").ring_alpha==0,"pulse expires");
  check(animation_state(k,1100,200,"none").scale==1,"classic appearance");
  Key seeded;seeded.down=true;
  check(animation_state(seeded,1000,200,"compress").scale<1 && animation_state(seeded,1000,200,"ripple").ring_alpha==0,"seeded held key does not invent a pulse");
  for(auto kind:{"pop","punch","bounce","wobble","flash","edge_pulse","lane_strobe"}){
    auto start=animation_state(k,1000,200,kind);
    auto pulse=animation_state(k,1040,200,kind);
    auto end=animation_state(k,1200,200,kind);
    check(start.scale==1 && start.stretch_x==1 && start.stretch_y==1,"new motion begins neutral");
    check(pulse.scale!=1 || pulse.stretch_x!=1 || pulse.stretch_y!=1 || pulse.offset_y!=0 || pulse.rotation!=0 ||
      pulse.flash_alpha>0 || pulse.ring_alpha>0 || pulse.lane_alpha>0,"new press motion visible on quick tap");
    check(end.scale==1 && end.stretch_x==1 && end.stretch_y==1 && end.offset_y==0 && end.rotation==0 &&
      end.flash_alpha==0 && end.ring_alpha==0 && end.lane_alpha==0,"new press motion settles exactly");
    auto quiet=animation_state(seeded,1040,200,kind);
    check(quiet.scale==1 && quiet.ring_alpha==0 && quiet.flash_alpha==0 && quiet.lane_alpha==0 &&
      quiet.offset_y==0 && quiet.rotation==0,"seeded input never fabricates a new press effect");
    check(press_pulse_animation(kind),"press-only scheduling");
  }
  check(!press_pulse_animation("spring"),"release spring scheduling preserved");
  auto punch=animation_state(k,1040,200,"punch");
  check(punch.stretch_y<1 && punch.stretch_x>1,"anisotropic squash");
  check(animation_state(k,1040,200,"wobble").rotation!=0,"rotation");
  auto disabled=scale_animation(punch,0);
  check(disabled.stretch_y==1 && disabled.stretch_x==1,"zero intensity");
  std::cout<<"animation interpolation, quick tap and settling PASS\n";
}
