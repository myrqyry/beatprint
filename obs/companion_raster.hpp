#pragma once
#include "companion_renderer.hpp"
#include "render_profile.hpp"
#include <memory>
#include <optional>
#include <vector>
namespace jkps {
struct CompanionRasterJob {
  Character character;
  CompanionInput input;
  Time now=0,since=0,submitted_at=0;
  uint64_t serial=0;
  bool labels=true,sleep=true,unavailable=false,cache_text=true,cache_deck=true;
  std::string font="Sans";
  int width=360,height=320;
  uint32_t background=0;
};
struct RasterFrame {
  int width=0,height=0,stride=0;
  Time model_time=0,submitted_at=0,ready_at=-1;
  uint64_t serial=0,generation=0;
  int64_t drawn_average=-1;
  bool failed=false;
  double paint_us=0;
  uint64_t deck_hits=0,deck_builds=0;
  std::vector<uint8_t> pixels;
};
enum class RasterWarmup {Cold,Warming,Ready,Failed};
// Bounded aggregate diagnostics; all timings are microseconds.
struct RasterMetrics {
  uint64_t submitted=0,started=0,finished=0,retired=0,pending_replaced=0,pending_invalidated=0;
  uint64_t published=0,taken=0,completed_replaced=0,completed_invalidated=0,failed=0;
  uint64_t warmup_attempts=0,warmed=0;
  double startup_us=-1,first_queue_us=-1,first_paint_us=-1;
  RenderSummary queue,paint;
};
class CompanionRasterWorker {
  struct Impl;
  std::unique_ptr<Impl> impl;
public:
  explicit CompanionRasterWorker(bool profile=false);
  ~CompanionRasterWorker();
  bool submit(CompanionRasterJob);
  bool prepare(CompanionRasterJob);
  bool shared_lane()const;
  RasterWarmup warmup_state();
  std::optional<RasterFrame> take();
  void recycle(RasterFrame&& frame);
  void invalidate();
  void shutdown();
  RasterMetrics metrics();
};
}
