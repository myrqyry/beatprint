#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace jkps {
enum class Activity { unknown, menu, selection, playing, results, watching, editor, multiplayer };
inline const char* activity_name(Activity a){
  switch(a){
    case Activity::menu:return "Menu";case Activity::selection:return "Song selection";
    case Activity::playing:return "Gameplay";case Activity::results:return "Results";
    case Activity::watching:return "Watching / spectating";case Activity::editor:return "Editor";
    case Activity::multiplayer:return "Multiplayer lobby";default:return "Unknown / disconnected";
  }
}
inline Activity tosu_activity(int state){
  switch(state){
    case 0:return Activity::menu;case 2:return Activity::playing;case 5:return Activity::selection;
    case 7:case 14:case 17:case 18:return Activity::results;
    case 1:case 4:return Activity::editor;case 11:case 12:case 13:return Activity::multiplayer;
    default:return Activity::unknown;
  }
}
inline Activity sc_activity(int state){
  switch(state){case 1:return Activity::menu;case 2:return Activity::playing;case 8:return Activity::watching;
    case 16:return Activity::editor;case 32:return Activity::results;default:return Activity::unknown;}
}
inline int parse_mode(std::string_view v){
  std::string s(v);for(char& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));
  if(s=="osu"||s=="standard"||s=="osu!standard")return 0;
  if(s=="taiko")return 1;
  if(s=="catchthebeat"||s=="catch"||s=="fruits"||s=="ctb")return 2;
  if(s=="mania")return 3;
  return -1;
}
struct GameContext{
  Activity activity=Activity::unknown;
  int mode=-1;
  bool operator==(const GameContext&)const=default;
};
struct VisibilityAction{int64_t item=0;bool visible=true;std::string source;};
struct DirectorRule{
  Activity activity=Activity::unknown;
  int mode=-1;
  std::string scene,transition;
  bool switch_scene=true;
  int duration=300;
  std::vector<VisibilityAction> visibility;
};
inline bool append_scene_rule(std::vector<DirectorRule>& rules,Activity activity,int mode,const std::string& scene){
  if(activity<Activity::menu||activity>Activity::multiplayer||mode< -1||mode>3||scene.empty()||scene.size()>128||rules.size()>=64)return false;
  for(const auto& r:rules)if(r.activity==activity&&r.mode==mode)return false;
  DirectorRule r;r.activity=activity;r.mode=mode;r.scene=scene;rules.push_back(std::move(r));return true;
}
inline const DirectorRule* select_rule(const std::vector<DirectorRule>& rules,GameContext context){
  if(context.activity==Activity::unknown)return nullptr;
  const DirectorRule* fallback=nullptr;
  for(auto& r:rules)if(r.activity==context.activity){
    if(r.mode>=0&&r.mode==context.mode)return &r;
    if(r.mode==-1&&!fallback)fallback=&r;
  }
  return fallback;
}
// Stable observational feed, independent of scene switching and manual override.
class StableObservation {
  GameContext published{};
  std::optional<GameContext> candidate;
  int64_t since=0;
public:
  std::optional<GameContext> observe(GameContext c,int64_t now,int delay){
    if(c.activity==Activity::unknown){
      candidate.reset();
      if(published.activity!=Activity::unknown){published={};return published;}
      return {};
    }
    if(c==published){candidate.reset();return {};}
    if(!candidate||*candidate!=c){candidate=c;since=now;}
    if(now-since<std::clamp(delay,0,5000))return {};
    published=c;candidate.reset();return c;
  }
  void reset(){*this=StableObservation{};}
};
// A state is consumed once, not once per telemetry message. Disconnects cancel
// pending work without resetting the last consumed state or a manual override.
class DirectorPolicy {
  std::optional<GameContext> candidate,consumed,blocked,last_known;
  int64_t since=0;
  std::string last_scene,expected;
  bool initialized=false;
public:
  void reset(){*this=DirectorPolicy{};}
  void expect_scene(std::string scene){expected=std::move(scene);}
  void cancel_expected(){expected.clear();}
  std::optional<GameContext> observe(GameContext c,const std::string& scene,int64_t now,int delay,bool protect){
    const bool valid=c.activity!=Activity::unknown;
    if(initialized&&scene!=last_scene){
      if(!expected.empty()&&scene==expected)expected.clear();
      else{
        expected.clear();
        if(protect){blocked=valid?std::optional<GameContext>(c):last_known;candidate.reset();}
      }
    }
    initialized=true;last_scene=scene;
    if(!valid){candidate.reset();return {};}
    last_known=c;
    if(blocked&&*blocked!=c)blocked.reset();
    if(protect&&blocked&&*blocked==c)return {};
    if(consumed&&*consumed==c){candidate.reset();return {};}
    if(!candidate||*candidate!=c){candidate=c;since=now;}
    if(now-since<std::clamp(delay,0,5000))return {};
    consumed=c;candidate.reset();return c;
  }
  bool overridden()const{return blocked.has_value();}
};
}
