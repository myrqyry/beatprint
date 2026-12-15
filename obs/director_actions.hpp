#pragma once
#include "director_policy.hpp"
#include <obs.h>
#include <memory>
namespace jkps {
struct SourceRelease{void operator()(obs_source_t* s)const{if(s)obs_source_release(s);}};
using SourceRef=std::unique_ptr<obs_source_t,SourceRelease>;
inline std::string source_uuid(obs_source_t* s){
  const char* id=s?obs_source_get_uuid(s):nullptr;return id?id:"";
}
struct ItemRelease{void operator()(obs_sceneitem_t* i)const{if(i)obs_sceneitem_release(i);}};
using ItemRef=std::unique_ptr<obs_sceneitem_t,ItemRelease>;
inline bool resolve_visibility(obs_scene_t* scene,const std::vector<VisibilityAction>& actions,std::vector<ItemRef>& items){
  items.clear();if(!scene||actions.size()>64)return false;
  std::vector<int64_t> ids;
  for(const auto& a:actions){
    if(a.item<=0||a.source.empty()||std::find(ids.begin(),ids.end(),a.item)!=ids.end()){items.clear();return false;}
    auto* item=obs_scene_find_sceneitem_by_id(scene,a.item);
    if(!item||source_uuid(obs_sceneitem_get_source(item))!=a.source){items.clear();return false;}
    obs_sceneitem_addref(item);items.emplace_back(item);ids.push_back(a.item);
  }
  return true;
}
inline void apply_visibility(const std::vector<ItemRef>& items,const std::vector<VisibilityAction>& actions){
  for(size_t i=0;i<items.size();++i)
    if(obs_sceneitem_visible(items[i].get())!=actions[i].visible)obs_sceneitem_set_visible(items[i].get(),actions[i].visible);
}
// OBS's native scene transition override is read synchronously by SetCurrentScene.
// Restore only user values, leaving original defaults and unrelated private data intact.
class ScopedSceneTransition{
  obs_data_t* data=nullptr;
  bool has_name=false,has_duration=false;
  std::string name;
  long long duration=0;
public:
  ScopedSceneTransition(obs_source_t* scene,obs_source_t* transition,int ms){
    if(!scene||!transition)return;
    data=obs_source_get_private_settings(scene);
    if(!data)return;
    has_name=obs_data_has_user_value(data,"transition");
    has_duration=obs_data_has_user_value(data,"transition_duration");
    name=obs_data_get_string(data,"transition");duration=obs_data_get_int(data,"transition_duration");
    obs_data_set_string(data,"transition",obs_source_get_name(transition));
    obs_data_set_int(data,"transition_duration",std::clamp(ms,50,20000));
  }
  ScopedSceneTransition(const ScopedSceneTransition&)=delete;
  ScopedSceneTransition& operator=(const ScopedSceneTransition&)=delete;
  ~ScopedSceneTransition(){
    if(!data)return;
    if(has_name)obs_data_set_string(data,"transition",name.c_str());else obs_data_unset_user_value(data,"transition");
    if(has_duration)obs_data_set_int(data,"transition_duration",duration);else obs_data_unset_user_value(data,"transition_duration");
    obs_data_release(data);
  }
};
}
