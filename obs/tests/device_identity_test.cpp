#include "device_identity.hpp"
#include <iostream>
#include <stdexcept>
#include <fstream>
#include <unistd.h>
using namespace jkps;
void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(){
 try{
  char pattern[]="/tmp/jkps-devices-XXXXXX";
  const auto* tmp=mkdtemp(pattern);check(tmp,"temporary directory");
  struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}} cleanup{tmp};
  auto root=cleanup.p;
  std::filesystem::create_directory(root/"by-id");
  std::filesystem::create_directory(root/"by-path");
  std::ofstream(root/"js0").put('a');
  std::ofstream(root/"js1").put('b');
  std::ofstream(root/"event2").put('c');
  std::filesystem::create_symlink("../js0",root/"by-id"/"controller");
  std::filesystem::create_symlink("../js0",root/"by-path"/"port");
  auto resolve=[&](std::string p,InputKind kind){return resolve_input(root,p,kind,false);};
  auto a=resolve("by-id/controller",InputKind::Joystick);
  check(a&&a==resolve("js0",InputKind::Joystick)&&a==resolve("by-path/port",InputKind::Joystick),"alias coalescing");
  check(!resolve("by-id/controller",InputKind::Tablet),"wrong interface rejected");
  check(!resolve("../outside",InputKind::Joystick),"traversal rejected");
  check(!resolve("by-id/missing",InputKind::Joystick),"missing stable identity never falls back");
  std::filesystem::remove(root/"by-id"/"controller");
  std::filesystem::create_symlink("../js1",root/"by-id"/"controller");
  auto b=resolve("by-id/controller",InputKind::Joystick);
  check(b&&b!=a&&b==resolve("js1",InputKind::Joystick),"renumbered persistent path");
  std::filesystem::remove(root/"by-id"/"controller");
  std::filesystem::create_symlink("../event2",root/"by-id"/"controller");
  check(!resolve("by-id/controller",InputKind::Joystick),"retarget to wrong kind rejected");
  std::filesystem::create_symlink("/dev/null",root/"by-id"/"escape");
  check(!resolve("by-id/escape",InputKind::Joystick),"outside root rejected");
  std::filesystem::rename(root/"js0",root/"old-js0");
  std::ofstream(root/"js0").put('d');
  check(resolve("js0",InputKind::Joystick)!=a,"same-number replacement has different node identity");
  check(!resolve_input(root,"js0",InputKind::Joystick),"production rejects regular files");
  check(pad_selection(3,"")=="js3"&&pad_selection(3,"/dev/input/by-id/controller")=="by-id/controller","explicit stable selection supersedes index");
  check(pad_selection(3,"/tmp/js0").empty(),"invalid explicit selection never falls back");
  std::cout<<"Device identity aliases, missing selection, retarget and validation PASS\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
