#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <memory>
#include <cmath>
#include <functional>
#include <cstdint>
#include "beatmap_view.hpp"
#include "director_policy.hpp"
namespace jkps {
enum class TelemetryTransport { Unknown, Http, WebSocket, StreamCompanion, AppBridge };
enum class TelemetryPhase { Disabled, Connecting, Streaming, Polling, Waiting };
struct TelemetryHealth {
  TelemetryPhase phase=TelemetryPhase::Disabled;
  uint64_t attempts=0,accepted=0,duplicates=0,failures=0;
  unsigned retry_ms=0;
  bool operator==(const TelemetryHealth&)const=default;
};
inline unsigned telemetry_retry_ms(unsigned consecutive){
  return 1000u << std::min(consecutive?consecutive-1:0u,3u);
}
struct HitErrorStats {
  size_t count=0,early=0,center=0,late=0;
  double mean=0,deviation=0;
};
inline HitErrorStats hit_error_stats(const std::vector<double>& samples){
  HitErrorStats s;
  double m2=0;
  for(double v:samples){
    if(!std::isfinite(v)||std::abs(v)>2000)continue;
    ++s.count;
    if(v<0)++s.early;else if(v>0)++s.late;else ++s.center;
    const auto delta=v-s.mean;s.mean+=delta/s.count;m2+=delta*(v-s.mean);
  }
  if(s.count)s.deviation=std::sqrt(std::max(0.,m2/s.count));
  return s;
}
struct NativeRhythm {
  std::string session;
  uint64_t sequence=0,source_ns=0,input_mask=0,judged_count=0;
  double health=0,beat=0,phase=0,energy=0,bass=0,mids=0,highs=0,onset=0;
  bool replay=false,paused=false,fever=false,kiai=false,has_audio=false;
  bool operator==(const NativeRhythm&)const=default;
};
struct TosuSnapshot {
  TelemetryTransport transport=TelemetryTransport::Unknown;
  bool playing=false;
  uint64_t continuity=0;
  std::optional<double> misses,slider_breaks,hit300,hit100,hit50,geki,katu,score,best_combo,map_combo,stars;
  std::optional<bool> in_break;
  GameContext context;
  std::optional<NativeRhythm> native;
  std::string title,artist,mods,difficulty,art_key,mapper;
  std::optional<double> accuracy,combo,pp,ur,bpm,progress;
  std::vector<double> errors;
  std::optional<double> map_time_ms,map_length_ms;
  std::vector<MapTiming> timing;
  std::vector<MapStrain> strain;
  bool operator==(const TosuSnapshot&)const=default;
};
// Transport observation metadata is deliberately separate from the
// semantic snapshot: receiving a duplicate must not repaint every HUD.
struct TelemetryReceipt {
  std::shared_ptr<const TosuSnapshot> snapshot;
  int64_t received_ms=-1,map_received_ms=-1;
  uint64_t clock_epoch=0;
};
using TelemetryPublish=std::function<void(std::optional<TosuSnapshot>,int64_t,bool)>;
std::optional<TosuSnapshot> parse_tosu(std::string_view json,bool include_map=true);
std::optional<TosuSnapshot> fetch_tosu(int port,bool include_map=true);
enum class TelemetryProvider { Tosu, StreamCompanion, AppBridge };
inline TelemetryProvider telemetry_provider(std::string_view name){
  return name=="appbridge"?TelemetryProvider::AppBridge:name=="sc"?TelemetryProvider::StreamCompanion:TelemetryProvider::Tosu;
}
inline const char* telemetry_provider_key(TelemetryProvider p){
  return p==TelemetryProvider::AppBridge?"appbridge":p==TelemetryProvider::StreamCompanion?"sc":"tosu";
}
inline const char* telemetry_provider_name(TelemetryProvider p){
  return p==TelemetryProvider::AppBridge?"AppBridge":p==TelemetryProvider::StreamCompanion?"StreamCompanion":"tosu";
}
class TosuPoller {
  struct Impl;
  std::unique_ptr<Impl> impl;
public:
  TosuPoller();
  ~TosuPoller();
  void configure(bool enabled,int port,TelemetryProvider provider=TelemetryProvider::Tosu,bool include_map=false);
  std::shared_ptr<const TosuSnapshot> shared_snapshot()const;
  std::optional<TosuSnapshot> snapshot()const;
  TelemetryHealth health()const;
  TelemetryReceipt receipt()const;
};
}
