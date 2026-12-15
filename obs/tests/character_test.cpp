#include "character.hpp"
#include <iostream>
#include <stdexcept>
#include <set>
using namespace jkps;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){
  auto classic=make_character("classic","",false,0xff39323a,0xffa9e7b5,"auto","auto");
  check(classic.species==Species::cat&&classic.coat==0xff39323a&&classic.eyes==0xffa9e7b5,"legacy appearance");
  auto a=make_character("seeded","Sage",false,0,0,"auto","auto");
  check(a==make_character("seeded","Sage",false,0,0,"auto","auto"),"stable named seed");
  check(character_seed("Sage")==0x5152348du,"stable FNV-1a seed");
  std::set<Species> species;
  std::set<uint32_t> coats;
  for(int i=0;i<128;++i){
    auto c=make_character("seeded",std::to_string(i),false,0,0,"auto","auto");
    species.insert(c.species);coats.insert(c.coat);
    check((c.coat>>24)==255&&(c.eyes>>24)==255,"opaque palette");
    check(c.head_width>=.92&&c.head_width<=1.08,"bounded proportions");
  }
  check(species.size()==7&&coats.size()>=12,"meaningful seeded variety");
  auto fox=make_character("fox","A",true,0x12776655,0x11443322,"spots","headphones");
  check(fox.species==Species::fox&&fox.coat==0xff776655&&fox.eyes==0xff443322,"explicit palette overrides");
  check(fox.marking==Marking::spots&&fox.accessory==Accessory::headphones,"explicit parts");
  check(make_character("unknown","",false,0,0,"unknown","unknown").species==Species::cat,"unknown preset falls back");
  std::cout<<"character generator, stable seeds, bounded variety and overrides PASS\n";
}
