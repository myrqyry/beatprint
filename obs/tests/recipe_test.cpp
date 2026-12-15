#include "character_recipe.hpp"
#include <stdexcept>
#include <iostream>
using namespace jkps;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
int main(){
  CharacterRecipe recipe{"Fixture",make_character("seeded","42",false,0,0,"auto","auto")};
  recipe.character.body=0xff123456;
  recipe.character.accessory_x=14;recipe.character.accessory_rotation=-25;
  recipe.character.paw_size=1.12;
  auto encoded=encode_recipe(recipe);
  auto parsed=decode_recipe(encoded);
  check(parsed&&*parsed==recipe,"exact recipe roundtrip");
  check(!decode_recipe("{}"),"reject missing schema");
  auto bad=encoded;bad.replace("\"version\":1","\"version\":2");
  check(!decode_recipe(bad),"reject unsupported version");
  bad=encoded;bad.replace("\"pawSize\":1.12","\"pawSize\":1000");
  check(!decode_recipe(bad),"reject oversized component");
  auto k=import_kurocat_palette(R"({"formatVersion":1,"name":"Tabby","palette":{"body":"#112233","headBody":"#443322","iris":"#aabbcc","earInner":"#ffccdd","tail":"#110022"},"regions":[]})");
  check(k&&k->character.coat==0xff223344&&k->character.body==0xff332211&&k->character.eyes==0xffccbbaa,"KuroCat palette maps RGB to ABGR");
  check(!import_kurocat_palette(R"({"formatVersion":2,"name":"Bad","palette":{"body":"#112233"}})"),"reject foreign version");
  check(!import_kurocat_palette(R"({"formatVersion":1,"name":"Bad","palette":{"body":"no"}})"),"reject invalid palette");
  auto keyboard=import_kurokb_palette(R"({"formatVersion":1,"colors":{"key":"#112233aa","accent":"#44aaff","darkText":false}})");
  check(keyboard&&keyboard->idle==0xaa332211&&keyboard->active==0xffffaa44&&keyboard->ink==0xfff6f4f4,"keyboard colors preserve alpha");
  check(!import_kurokb_palette(R"({"formatVersion":1,"colors":{"key":"#112233","accent":"no"}})"),"reject malformed keyboard color");
  std::cout<<"Recipe roundtrip, validation and KuroCat palette subset PASS\n";
}
