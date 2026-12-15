#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
namespace jkps {
enum class Species{cat,rabbit,fox,bear,frog,axolotl,robot};
enum class Marking{none,blaze,spots,stripes};
enum class Accessory{none,bow,headphones,antenna};
struct Character{
  Species species=Species::cat;
  uint32_t coat=0xff39323a,eyes=0xffa9e7b5,accent=0xffa57ac3;
  Marking marking=Marking::none;
  Accessory accessory=Accessory::none;
  double head_width=1,ear_size=1;
  // Zero means inherit the procedural coat/palette; recipe colors are opaque ABGR.
  uint32_t body=0,ear=0,paw=0,tail=0,belly=0;
  double body_width=1,paw_size=1,tail_size=1;
  double accessory_x=0,accessory_y=0,accessory_scale=1,accessory_rotation=0;
  bool operator==(const Character&)const=default;
};
struct CharacterPreset{const char* id;const char* name;Species species;uint32_t coat,eyes,accent;Marking marking;Accessory accessory;};
inline constexpr std::array character_presets{
  CharacterPreset{"classic","Classic cat (custom colors)",Species::cat,0xff39323a,0xffa9e7b5,0xffa57ac3,Marking::none,Accessory::none},
  CharacterPreset{"rabbit","Marshmallow rabbit",Species::rabbit,0xffe8d5e8,0xff7b457a,0xffa47ad1,Marking::none,Accessory::bow},
  CharacterPreset{"fox","Ember fox",Species::fox,0xff3575dd,0xff71cbe9,0xffd7e9fc,Marking::blaze,Accessory::none},
  CharacterPreset{"bear","Honey bear",Species::bear,0xff547da7,0xff334c63,0xffa6d6f6,Marking::none,Accessory::none},
  CharacterPreset{"frog","Moss frog",Species::frog,0xff6da663,0xff8fe5e9,0xffbbdcce,Marking::spots,Accessory::none},
  CharacterPreset{"axolotl","Bubble axolotl",Species::axolotl,0xffd3a0f5,0xff796aab,0xff9e52dc,Marking::spots,Accessory::none},
  CharacterPreset{"robot","Pixel robot",Species::robot,0xffb2b4a3,0xffe1f887,0xffdcb174,Marking::none,Accessory::antenna}
};
// Stable v1 mapping. Use explicit unsigned arithmetic, not std::hash or global RNG.
inline uint32_t character_seed(std::string_view seed){
  uint32_t hash=2166136261u;
  for(unsigned char c:seed.substr(0,128)){hash^=c;hash*=16777619u;}
  return hash;
}
inline uint32_t character_mix(uint32_t x){
  x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return x;
}
inline Character make_character(std::string_view preset,std::string_view seed,bool override_colors,
  uint32_t coat,uint32_t eyes,std::string_view marking,std::string_view accessory){
  auto h=character_seed(seed);
  const bool generated=preset=="seeded";
  const CharacterPreset* p=&character_presets[0];
  if(generated)p=&character_presets[character_mix(h)%character_presets.size()];
  else for(auto& item:character_presets)if(preset==item.id){p=&item;break;}
  Character c{p->species,p->coat,p->eyes,p->accent,p->marking,p->accessory};
  if(generated){
    // Species palettes remain coherent, with deterministic light/dark and hue variants.
    constexpr std::array<uint32_t,14> colors{
      0xff39323a,0xffbba2ce,0xffdfcaea,0xff6599bc,0xff82bfc9,0xff78aa68,0xffc1c977,
      0xff8e76b8,0xffe0b6a1,0xffb7cbe2,0xff956858,0xff5579cf,0xffd0b2f1,0xffc8e0b9};
    constexpr std::array<uint32_t,6> eye_colors{0xffa9e7b5,0xff86dff5,0xfff3c398,0xffdfade7,0xff7769a4,0xff4e6179};
    c.coat=colors[character_mix(h+1)%colors.size()];
    c.eyes=eye_colors[character_mix(h+2)%eye_colors.size()];
    c.accent=colors[character_mix(h+3)%colors.size()];
    c.marking=static_cast<Marking>(character_mix(h+4)%4);
    c.accessory=static_cast<Accessory>(character_mix(h+5)%4);
    c.head_width=.92+.01*(character_mix(h+6)%17);
    c.ear_size=.90+.01*(character_mix(h+7)%21);
  }
  if(override_colors||(!generated&&p==&character_presets[0])){c.coat=coat|0xff000000u;c.eyes=eyes|0xff000000u;}
  if(marking=="none")c.marking=Marking::none;
  else if(marking=="blaze")c.marking=Marking::blaze;
  else if(marking=="spots")c.marking=Marking::spots;
  else if(marking=="stripes")c.marking=Marking::stripes;
  if(accessory=="none")c.accessory=Accessory::none;
  else if(accessory=="bow")c.accessory=Accessory::bow;
  else if(accessory=="headphones")c.accessory=Accessory::headphones;
  else if(accessory=="antenna")c.accessory=Accessory::antenna;
  return c;
}
}
