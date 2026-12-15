#include "companion_raster.hpp"
#include "draw_helpers.hpp"
#include "raster_mailbox.hpp"
#include "raster_surface.hpp"
#include <chrono>
#include <cstring>
#include <utility>
namespace jkps {
namespace {
struct ContextDelete{void operator()(cairo_t* c)const{if(c)cairo_destroy(c);}};
struct CompanionPainter{
  RasterSurface raster;
  CompanionDeckCache deck;
  RasterFrame operator()(const CompanionRasterJob& job,std::vector<uint8_t> pixels){
    RasterFrame result;result.pixels=std::move(pixels);
    result.width=job.width;result.height=job.height;result.model_time=job.now;result.serial=job.serial;result.submitted_at=job.submitted_at;
    const auto start=std::chrono::steady_clock::now();
    auto surface=raster.create(result.pixels,job.width,job.height,result.stride,job.cache_text);
    if(!surface){result.failed=true;return result;}
    std::unique_ptr<cairo_t,ContextDelete> c(cairo_create(surface.get()));
    cairo_set_operator(c.get(),CAIRO_OPERATOR_SOURCE);rgba(c.get(),job.background);cairo_paint(c.get());
    cairo_set_operator(c.get(),CAIRO_OPERATOR_OVER);
    const auto hits=deck.hits(),builds=deck.builds();
    render_companion(c.get(),job.character,job.input,job.now,job.since,job.labels,job.sleep,job.font,job.width,job.height,job.unavailable,job.cache_deck?&deck:nullptr);
    result.deck_hits=deck.hits()-hits;result.deck_builds=deck.builds()-builds;
    if(cairo_status(c.get())!=CAIRO_STATUS_SUCCESS){result.failed=true;return result;}
    c.reset();cairo_surface_flush(surface.get());
    if(cairo_surface_status(surface.get())!=CAIRO_STATUS_SUCCESS){result.failed=true;return result;}
    surface.reset();
    result.paint_us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
    return result;
  }
};
}
struct CompanionRasterWorker::Impl{
  RasterMailbox<CompanionRasterJob,CompanionPainter> mailbox;
  explicit Impl(bool profile):mailbox(profile){}
};
CompanionRasterWorker::CompanionRasterWorker(bool profile):impl(std::make_unique<Impl>(profile)){}
CompanionRasterWorker::~CompanionRasterWorker()=default;
bool CompanionRasterWorker::submit(CompanionRasterJob job){
  if(job.width<1||job.width>720||job.height<1||job.height>640)return false;
  return impl->mailbox.submit(std::move(job));
}
bool CompanionRasterWorker::prepare(CompanionRasterJob job){
  if(job.width<1||job.width>720||job.height<1||job.height>640)return false;
  return impl->mailbox.prepare(std::move(job));
}
bool CompanionRasterWorker::shared_lane()const{return impl->mailbox.shared_lane();}
RasterWarmup CompanionRasterWorker::warmup_state(){return impl->mailbox.warmup_state();}
std::optional<RasterFrame> CompanionRasterWorker::take(){return impl->mailbox.take();}
void CompanionRasterWorker::recycle(RasterFrame&& frame){impl->mailbox.recycle(std::move(frame));}
void CompanionRasterWorker::invalidate(){impl->mailbox.invalidate();}
void CompanionRasterWorker::shutdown(){impl->mailbox.shutdown();}
RasterMetrics CompanionRasterWorker::metrics(){return impl->mailbox.metrics();}
}
