#pragma once
#include "overlay_model.hpp"
#include <array>
#include <charconv>
#include <optional>
namespace jkps {
struct Slot { int x,y,span=1; bool operator==(const Slot&)const=default; };
struct Layout {
  std::vector<Slot> slots;
  int cols=1,rows=1;
  bool custom=false,invalid=false;
};
inline std::optional<int> number(const std::string& text,int lo,int hi){
  auto s=trim(text);int value=0;
  auto result=std::from_chars(s.data(),s.data()+s.size(),value);
  if(result.ec!=std::errc{} || result.ptr!=s.data()+s.size() || value<lo || value>hi)return {};
  return value;
}
inline Layout make_layout(size_t count,int columns,const std::string& positions){
  count=std::min<size_t>(count,32);
  columns=std::max(std::clamp(columns,1,16),(static_cast<int>(count)+3)/4);
  Layout automatic;
  automatic.cols=std::max(1,std::min(columns,static_cast<int>(count)));
  automatic.rows=std::max(1,(static_cast<int>(count)+columns-1)/columns);
  for(size_t i=0;i<count;++i)
    automatic.slots.push_back({static_cast<int>(i)%columns,static_cast<int>(i)/columns,1});
  if(trim(positions).empty())return automatic;
  automatic.invalid=true;
  Layout result;result.custom=true;
  std::array<std::array<bool,16>,8> used{};
  for(size_t p=0;;){
    auto end=positions.find(',',p);
    auto token=positions.substr(p,end-p);
    auto a=token.find(':'), b=a==std::string::npos?a:token.find(':',a+1);
    if(a==std::string::npos || result.slots.size()>=count)return automatic;
    auto x=number(token.substr(0,a),0,15),y=number(token.substr(a+1,b==std::string::npos?b:b-a-1),0,7);
    auto span=b==std::string::npos?std::optional<int>(1):number(token.substr(b+1),1,16);
    if(!x || !y || !span || *x+*span>16)return automatic;
    for(int i=*x;i<*x+*span;++i){
      if(used[*y][i])return automatic;
      used[*y][i]=true;
    }
    result.slots.push_back({*x,*y,*span});
    result.cols=std::max(result.cols,*x+*span);
    result.rows=std::max(result.rows,*y+1);
    if(end==std::string::npos)break;
    p=end+1;
  }
  return result.slots.size()==count?result:automatic;
}
inline bool can_place(const std::vector<Slot>& slots,size_t index,Slot candidate){
  if(index>=slots.size() || candidate.x<0 || candidate.y<0 || candidate.y>=8 ||
     candidate.span<1 || candidate.span>16 || candidate.x>16-candidate.span)return false;
  for(size_t i=0;i<slots.size();++i){
    const auto s=slots[i];
    if(i!=index && s.y==candidate.y && candidate.x<s.x+s.span && s.x<candidate.x+candidate.span)return false;
  }
  return true;
}
inline bool move_slot(std::vector<Slot>& slots,size_t index,Slot candidate){
  if(!can_place(slots,index,candidate))return false;
  slots[index]=candidate;return true;
}
// Reflect the occupied rectangle, not the entire empty editor grid.
// Lane order and widths are unchanged. Validate before replacing anything.
inline bool mirror_slots(std::vector<Slot>& slots,bool horizontal){
  if(slots.empty())return false;
  int lo=horizontal?16:8,hi=0;
  for(size_t i=0;i<slots.size();++i){
    auto slot=slots[i];
    if(!can_place(slots,i,slot))return false;
    int start=horizontal?slot.x:slot.y;
    lo=std::min(lo,start);hi=std::max(hi,start+(horizontal?slot.span:1));
  }
  auto next=slots;
  for(auto& slot:next){
    if(horizontal)slot.x=lo+hi-slot.x-slot.span;
    else slot.y=lo+hi-slot.y-1;
  }
  if(next==slots)return false;
  slots=std::move(next);return true;
}
inline std::string serialize_slots(const std::vector<Slot>& slots){
  std::string result;
  for(auto s:slots){
    if(!result.empty())result+=',';
    result+=std::to_string(s.x)+":"+std::to_string(s.y);
    if(s.span!=1)result+=":"+std::to_string(s.span);
  }
  return result;
}
inline std::vector<std::optional<uint32_t>> parse_colors(const std::string& input){
  std::vector<std::optional<uint32_t>> result;
  for(size_t p=0; p<=input.size() && result.size()<32;){
    auto end=input.find(',',p);auto s=trim(input.substr(p,end-p));
    std::optional<uint32_t> color;
    if((s.size()==7 || s.size()==9) && s[0]=='#'){
      uint32_t v=0;
      auto parsed=std::from_chars(s.data()+1,s.data()+s.size(),v,16);
      if(parsed.ec==std::errc{} && parsed.ptr==s.data()+s.size()){
        if(s.size()==7)v=(v<<8)|255;
        color=((v&255)<<24)|((v&0xff00)<<8)|((v&0xff0000)>>8)|((v&0xff000000)>>24);
      }
    }
    result.push_back(color);
    if(end==std::string::npos)break;
    p=end+1;
  }
  return result;
}
}
