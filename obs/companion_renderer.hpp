#pragma once
#include "character.hpp"
#include "companion.hpp"
#include <cairo/cairo.h>
#include <memory>
namespace jkps {
class CompanionDeckCache {
  struct State;
  std::unique_ptr<State> state;
  uint64_t hit_count=0,build_count=0;
public:
  CompanionDeckCache();
  ~CompanionDeckCache();
  uint64_t hits()const{return hit_count;}
  uint64_t builds()const{return build_count;}
  bool prepare(cairo_t*,const CompanionInput&,const std::vector<CompanionRect>&,bool,const std::string&,int,int);
  bool draw(cairo_t*,size_t);
};
void render_companion(cairo_t*,const Character&,const CompanionInput&,Time now,Time since,
                      bool labels,bool sleep,const std::string& font,int width,int height,bool unavailable=false,CompanionDeckCache* deck_cache=nullptr);
}
