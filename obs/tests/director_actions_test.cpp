#include "director_actions.hpp"
#include <stdexcept>
#include <iostream>
using namespace jkps;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){
  if(!obs_startup("en-US",nullptr,nullptr))return 1;
  {
    auto* scene=obs_scene_create("Director fixture");
    auto* first=obs_scene_create("Camera fixture");
    auto* second=obs_scene_create("Handcam fixture");
    check(scene&&first&&second,"real scene creation");
    auto* a=obs_scene_add(scene,obs_scene_get_source(first));
    auto* b=obs_scene_add(scene,obs_scene_get_source(second));
    check(a&&b,"actual scene items");
    std::vector<VisibilityAction> actions{{obs_sceneitem_get_id(a),false,source_uuid(obs_sceneitem_get_source(a))},
      {obs_sceneitem_get_id(b),true,source_uuid(obs_sceneitem_get_source(b))}};
    obs_sceneitem_set_visible(b,false);
    std::vector<ItemRef> items;
    auto invalid=actions;invalid[1].source="wrong-uuid";
    check(!resolve_visibility(scene,invalid,items)&&items.empty()&&obs_sceneitem_visible(a)&&!obs_sceneitem_visible(b),"preflight rejects stale source without partial actions");
    invalid=actions;invalid.push_back(actions[0]);
    check(!resolve_visibility(scene,invalid,items)&&items.empty(),"conflicting duplicate rejected");
    check(resolve_visibility(scene,actions,items),"stable UUID and item ID");
    obs_source_set_name(obs_scene_get_source(first),"Renamed camera fixture");
    apply_visibility(items,actions);
    check(!obs_sceneitem_visible(a)&&obs_sceneitem_visible(b),"native visibility applied");
    items.clear();
    auto* target=obs_scene_get_source(scene);
    auto* settings=obs_source_get_private_settings(target);
    obs_data_set_string(settings,"transition","Original");
    obs_data_set_int(settings,"transition_duration",800);
    {
      // Scope only needs an OBS source name, as used by OBS's private transition override.
      ScopedSceneTransition override(target,obs_scene_get_source(second),250);
      check(std::string(obs_data_get_string(settings,"transition"))=="Handcam fixture"&&obs_data_get_int(settings,"transition_duration")==250,"temporary override");
    }
    check(std::string(obs_data_get_string(settings,"transition"))=="Original"&&obs_data_get_int(settings,"transition_duration")==800,"prior values restored");
    obs_data_unset_user_value(settings,"transition");obs_data_unset_user_value(settings,"transition_duration");
    {ScopedSceneTransition override(target,obs_scene_get_source(second),200);}
    check(!obs_data_has_user_value(settings,"transition")&&!obs_data_has_user_value(settings,"transition_duration"),"absent values restored");
    obs_data_release(settings);
    obs_sceneitem_remove(a);
    check(!resolve_visibility(scene,actions,items)&&items.empty(),"removed item invalidates rule");
    obs_scene_release(scene);obs_scene_release(first);obs_scene_release(second);
  }
  obs_shutdown();
  std::cout<<"Native scene items, visibility preflight, rename, removal and temporary overrides PASS\n";
}
