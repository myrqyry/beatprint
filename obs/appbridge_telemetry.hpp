#pragma once
#include "tosu.hpp"
#include <functional>
namespace jkps {
std::optional<TosuSnapshot> parse_appbridge(std::string_view json);
// Single owned Unix datagram endpoint. Cancels promptly and expires silence,
// without interpreting source monotonic time as OBS presentation time.
void run_appbridge_session(const std::function<bool()>& cancelled,
                  const std::function<void(std::optional<TosuSnapshot>)>& publish);
}
