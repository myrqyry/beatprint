#include "layout.hpp"
#include <stdexcept>
#include <iostream>
using namespace jkps;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(){
  auto grid=make_layout(4,4,"1:0,0:1,1:1,2:1");
  check(grid.custom && grid.cols==3 && grid.rows==2 && grid.slots[0].x==1,"WASD geometry");
  auto wide=make_layout(3,4,"0:0,1:0:3,0:1:4");
  check(wide.custom && wide.cols==4 && wide.slots[1].span==3,"variable key widths");
  for(auto invalid:{"0:0,0:0,2:0","0:0,1:0","0:0,15:0:2,0:1","0:0,1:9,0:1","0:0,1:0:0,0:1","0:0,1:0:2junk,0:1","0:0,1:0,0:1,"}){
    auto l=make_layout(3,2,invalid);
    check(!l.custom && l.invalid && l.cols==2 && l.rows==2,"invalid placement falls back safely");
  }
  auto basic=make_layout(32,1,"");
  check(!basic.custom && !basic.invalid && basic.rows==4 && basic.cols==8,"preserve default row cap");
  auto c=parse_colors("#ff0000, #12ab34cc, , invalid, #00000000");
  check(c.size()==5 && c[0]==0xff0000ff && c[1]==0xcc34ab12 && !c[2] && !c[3] && c[4]==0,"RGBA parsing and transparent accent");
  check(parse_colors(std::string(200,'a')).size()==1,"long invalid color safe");
  auto slots=make_layout(3,3,"").slots;
  check(!move_slot(slots,0,{1,0,1}),"reject collision");
  check(move_slot(slots,0,{0,1,2}) && slots[0].span==2,"move and resize");
  check(!move_slot(slots,0,{15,0,2}) && slots[0].x==0,"reject boundary");
  auto serial=serialize_slots(slots);
  auto roundtrip=make_layout(3,3,serial);
  check(roundtrip.custom && roundtrip.slots[0].y==1 && roundtrip.slots[0].span==2,"editor geometry round trip");
  auto asymmetric=make_layout(3,4,"2:1:2,5:1,3:3:3").slots;
  auto original=asymmetric;
  check(mirror_slots(asymmetric,true),"horizontal mirror");
  check(serialize_slots(asymmetric)=="4:1:2,2:1,2:3:3","mirror within occupied bounds preserves spans");
  check(mirror_slots(asymmetric,true)&&asymmetric==original,"horizontal mirror twice restores exact slots");
  check(mirror_slots(asymmetric,false)&&serialize_slots(asymmetric)=="2:3:2,5:3,3:1:3","vertical mirror");
  check(mirror_slots(asymmetric,false)&&asymmetric==original,"vertical mirror twice restores exact slots");
  std::vector<Slot> invalid{{0,0,2},{1,0,1}};
  auto unchanged=invalid;
  check(!mirror_slots(invalid,true)&&invalid==unchanged,"invalid mirror atomic");
  std::vector<Slot> empty;
  check(!mirror_slots(empty,true),"empty mirror no-op");
  std::cout<<"layout and colors PASS\n";
}
