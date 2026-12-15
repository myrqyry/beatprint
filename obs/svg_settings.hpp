#pragma once
#include "svg_art.hpp"
#include <obs.h>
namespace jkps {
inline std::vector<SvgSpec> read_svg_settings(obs_data_t* data,const std::vector<Binding>& bindings){
  std::vector<SvgSpec> result(bindings.size());
  auto* array=obs_data_get_array(data,"svg_art");
  if(!array)return result;
  for(size_t i=0;i<std::min<size_t>(obs_data_array_count(array),128);++i){
    auto* entry=obs_data_array_item(array,i);
    const auto name=lower(obs_data_get_string(entry,"input"));
    auto it=std::find_if(bindings.begin(),bindings.end(),[&](auto& b){return lower(b.name)==name;});
    if(it!=bindings.end()){
      auto& spec=result[size_t(it-bindings.begin())];
      spec.idle=obs_data_get_string(entry,"idle");spec.pressed=obs_data_get_string(entry,"pressed");
      spec.replace=obs_data_get_bool(entry,"replace");
      spec.tint=obs_data_has_user_value(entry,"tint")?obs_data_get_bool(entry,"tint"):true;
      spec.label=obs_data_get_bool(entry,"label");
    }
    obs_data_release(entry);
  }
  obs_data_array_release(array);
  return result;
}
inline void write_svg_settings(obs_data_t* data,const std::vector<Binding>& bindings,const std::vector<SvgSpec>& specs){
  auto* array=obs_data_array_create();
  for(size_t i=0;i<std::min(bindings.size(),specs.size());++i){
    const auto& spec=specs[i];if(spec.empty())continue;
    auto* entry=obs_data_create();
    obs_data_set_string(entry,"input",bindings[i].name.c_str());
    obs_data_set_string(entry,"idle",spec.idle.c_str());obs_data_set_string(entry,"pressed",spec.pressed.c_str());
    obs_data_set_bool(entry,"replace",spec.replace);obs_data_set_bool(entry,"tint",spec.tint);obs_data_set_bool(entry,"label",spec.label);
    obs_data_array_push_back(array,entry);obs_data_release(entry);
  }
  obs_data_set_array(data,"svg_art",array);obs_data_array_release(array);
}
}
