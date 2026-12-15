#pragma once
#include "tosu.hpp"
#include <functional>
namespace jkps {
class ScTokens {
  std::optional<TosuSnapshot> state;
  bool status_known=false;
  std::optional<bool> running;
  std::string background_hash;
  std::optional<double> map_id,time,total_time;
public:
  std::optional<TosuSnapshot> apply(std::string_view message);
};
// Full-state v2 stream; returns on EOF, malformed data, inactivity,
 // connection failure or cancellation. No subscription payload required.
void run_tosu_session(int port,const std::function<bool()>& include_map,
                      const std::function<bool()>& cancelled,
                      const std::function<void(std::optional<TosuSnapshot>)>& publish);
void run_sc_session(int port,bool include_map,const std::function<bool()>& cancelled,
                    const std::function<void(std::optional<TosuSnapshot>)>& publish);
}
