#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <algorithm>
#include <sys/stat.h>
#include <unistd.h>
#include <tuple>
namespace jkps {
enum class InputKind { Joystick, Tablet };
struct InputIdentity {
  std::string node;
  dev_t filesystem=0,device=0;
  ino_t inode=0;
  bool operator==(const InputIdentity&)const=default;
  bool operator<(const InputIdentity& b)const{
    return std::tie(node,filesystem,device,inode)<std::tie(b.node,b.filesystem,b.device,b.inode);
  }
  bool matches(int fd)const{
    struct stat s{};
    return fd>=0&&fstat(fd,&s)==0&&S_ISCHR(s.st_mode)&&
      s.st_dev==filesystem&&s.st_rdev==device&&s.st_ino==inode;
  }
};
inline bool numbered_node(const std::string& name,InputKind kind){
  const std::string prefix=kind==InputKind::Joystick?"js":"event";
  return name.starts_with(prefix)&&name.size()>prefix.size()&&
    std::all_of(name.begin()+prefix.size(),name.end(),[](char c){return c>='0'&&c<='9';});
}
inline bool valid_input_selection(const std::string& path,InputKind kind){
  if(path.empty()||path.size()>512||path.find('\0')!=std::string::npos)return false;
  if(numbered_node(path,kind))return true;
  auto slash=path.find('/');
  if(slash==std::string::npos)return false;
  auto dir=path.substr(0,slash),name=path.substr(slash+1);
  return (dir=="by-id"||dir=="by-path")&&!name.empty()&&name!="."&&name!=".."&&
    name.find('/')==std::string::npos;
}
inline std::string input_relative(const std::string& path,InputKind kind){
  constexpr std::string_view prefix="/dev/input/";
  if(!path.starts_with(prefix))return {};
  auto relative=path.substr(prefix.size());
  return valid_input_selection(relative,kind)?relative:std::string{};
}
inline std::string pad_selection(int index,const std::string& explicit_path){
  if(!explicit_path.empty())return input_relative(explicit_path,InputKind::Joystick);
  return index>=0&&index<=15?"js"+std::to_string(index):std::string{};
}
inline std::optional<InputIdentity> resolve_input(const std::filesystem::path& root,
    const std::string& selection,InputKind kind,bool character_only=true){
  if(!valid_input_selection(selection,kind))return {};
  std::error_code ec;
  auto base=std::filesystem::canonical(root,ec);
  if(ec)return {};
  auto path=std::filesystem::canonical(base/selection,ec);
  if(ec||path.parent_path()!=base||!numbered_node(path.filename().string(),kind))return {};
  struct stat s{};
  if(stat(path.c_str(),&s)!=0||(character_only&&!S_ISCHR(s.st_mode)))return {};
  return InputIdentity{path.string(),s.st_dev,s.st_rdev,s.st_ino};
}
// No device opens during enumeration; resolve only symlinks to current joydev
// nodes. By-id and by-path are deliberately separate choices.
inline std::vector<std::string> persistent_controllers(){
  std::vector<std::string> out;
  for(auto dir:{"by-id","by-path"}){
    std::error_code ec;
    for(std::filesystem::directory_iterator it(std::filesystem::path("/dev/input")/dir,ec),end;
        !ec&&it!=end&&out.size()<128;it.increment(ec)){
      auto relative=std::string(dir)+"/"+it->path().filename().string();
      if(resolve_input("/dev/input",relative,InputKind::Joystick))out.push_back("/dev/input/"+relative);
    }
  }
  std::sort(out.begin(),out.end());return out;
}
}
