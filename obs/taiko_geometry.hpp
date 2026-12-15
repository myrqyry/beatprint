#pragma once
#include "layout.hpp"
#include <array>
#include <string_view>
namespace jkps {
template<class Lanes>
inline bool taiko_layout(const Layout& layout,const Lanes& lanes){
  if(lanes.size()!=4||layout.invalid||layout.rows!=1||layout.cols!=4||layout.slots.size()!=4)return false;
  constexpr std::array<std::string_view,4> roles{"KAT L","DON L","DON R","KAT R"};
  for(size_t i=0;i<4;++i){
    std::string_view label=lanes[i].label;
    if(i==0&&label=="KA L")label="KAT L";
    if(i==3&&label=="KA R")label="KAT R";
    if(label!=roles[i]||layout.slots[i]!=Slot{int(i),0,1})return false;
  }
  return true;
}
inline constexpr bool taiko_rim(size_t i){return i==0||i==3;}
inline constexpr double taiko_cx=180,taiko_cy=252,taiko_radius=52;
inline constexpr std::array<double,4> taiko_targets{135,158,202,225};
}
