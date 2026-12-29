#include <QApplication>
#include <QClipboard>
#include <QFontDialog>
#include <QRandomGenerator>
#include <QThread>
#include <QMessageBox>
#include <QFileDialog>
#include <QFile>
#include <QDialog>
#include <QDialogButtonBox>
#include <QTabWidget>
#include <QListWidget>
#include <QLabel>
#include <QVBoxLayout>
#include <QTimer>
#include <QPushButton>
#include <QImage>
#include <QPixmap>
#include <QPainter>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QInputDialog>
#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <set>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QFileInfo>
#include "skin_pack.hpp"
#include <obs-module.h>
#include <obs-nix-platform.h>
#include <graphics/graphics.h>
#include <cairo/cairo.h>
#include <pango/pangocairo.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <utility>
#include <unordered_map>
#include <cstring>
#include <cstdlib>
#include <string_view>
#include "companion.hpp"
#include "taiko_painter.hpp"
#include "relative_motion.hpp"
#include "companion_cadence.hpp"
#include "character.hpp"
#include "draw_helpers.hpp"
#include "render_profile.hpp"
#include "companion_renderer.hpp"
#include "companion_raster.hpp"
#include "raster_mailbox.hpp"
#include "raster_surface.hpp"
#include "render_pacer.hpp"
#include "clock_bridge.hpp"
#include "character_recipe.hpp"
#include "character_workshop.hpp"
#include "director.hpp"
#include "x11_input.hpp"
#include "capture_worker.hpp"
#include "practice.hpp"
#include "layout.hpp"
#include "game_presets.hpp"
#include "gamepad_input.hpp"
#include "animation.hpp"
#include "trail_fx.hpp"
#include "svg_settings.hpp"
#include "tosu.hpp"
#include "beatmap_artwork.hpp"
#include "artwork_palette_v1.h"
#include <util/platform.h>
#include "tablet_input.hpp"
namespace jkps { bool edit_source_layout(obs_source_t* source); bool skin_dialog(obs_source_t* source,bool importing,const char* asset_directory); }

OBS_DECLARE_MODULE()
MODULE_EXPORT const char* obs_module_name(void){return "Beatprint Overlay";}
MODULE_EXPORT const char* obs_module_description(void){return "Native rhythm-game input overlay for Linux";}

namespace {
using namespace jkps;
jkps::Time clock_ms(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
bool input_analytics_panel(std::string_view panel){
  return panel=="lane-balance"||panel=="chords"||panel=="bursts"||
    panel=="lane-holds"||panel=="lane-cadence"||panel=="streams"||panel=="consistency"||panel=="activity-map"||panel=="rate-comparison";
}
struct RenderState;
struct CompanionFeed{
  std::mutex mutex;
  CompanionInput state;
  synapse_artwork_palette_v1 palette{};
  bool live=false;
  size_t hud_readers=0,health_readers=0,analytics_readers=0,peak_readers=0,encoder_readers=0;
  std::shared_ptr<const RenderState> hud_snapshot;
};
std::mutex feed_registry_mutex;
std::unordered_map<std::string,std::weak_ptr<CompanionFeed>> feed_registry;
std::shared_ptr<CompanionFeed> lookup_feed(const std::string& id){
  if(id.empty())return {};
  std::lock_guard lock(feed_registry_mutex);
  auto it=feed_registry.find(id);
  return it==feed_registry.end()?nullptr:it->second.lock();
}
struct Settings {
  int width=84,height=74,trail=135,gap=8,cols=4,radius=10,duration=750;
  bool stats=true,counts=true,graph=false,show_keys=true,trail_down=false,trail_fade=false,publish_only=false;
  int graph_height=74,graph_seconds=10,release_ms=0,key_font_size=0;
  int pad_index=0,pad_threshold=60;
  bool rhythm=false,rhythm_holds=false,tosu=false,tablet=false,map_view=false,mouse_aim_capture=false;
  std::string tablet_path,pad_path,input_backend="auto",keyboard_path,mouse_path,encoder_path;
  std::array<int,2> encoder_codes{-1,-1},encoder_counts{120,120};
  std::string artwork_mode="off";
  bool artwork_palette=false,artwork_backdrop=false,artwork_full_theme=false;
  int artwork_height=112,artwork_strength=70;
  bool needs_art()const{return artwork_mode!="off"||artwork_palette||artwork_backdrop||artwork_full_theme;}
  bool reaction_feed=false,practice_attempts=false,chart_clock=false;
  int chart_age_ms=250;
  bool needs_map_timing()const{return map_view||chart_clock;}
  bool needs_telemetry()const{return tosu||map_view||needs_art()||reaction_feed||practice_attempts||chart_clock;}
  int tablet_height=110;
  int tosu_port=24050,sc_port=20727;
  TelemetryProvider telemetry_provider=TelemetryProvider::Tosu;
  int telemetry_port()const{return telemetry_provider==TelemetryProvider::AppBridge?0:telemetry_provider==TelemetryProvider::StreamCompanion?sc_port:tosu_port;}
  std::string telemetry_name()const{return telemetry_provider_name(telemetry_provider);}
  int rhythm_seconds=4,rhythm_row=14,reference_bpm=0,subdivision=2;
  AnalyticsPolicy analytics_policy;
  std::string style="solid",font="Sans",positions,animation="none";
  int animation_ms=240,animation_strength=100,trail_strength=100,trail_density=5;
  std::string trail_fx="solid";
  std::string companion_link,companion_deck="keys";
  CompanionAim companion_aim;
  ControllerAppearance companion_appearance=ControllerAppearance::automatic;
  ControllerFinish companion_finish=ControllerFinish::classic;
  bool companion_fingers=false,companion_reactions=false,companion_analog=false,companion_relative=false;
  int companion_expression=0;
  ReactionPolicy reaction_policy;
  std::vector<int> companion_finger_map;
  uint32_t companion_coat=0xff39323a,companion_eyes=0xffa9e7b5;
  Character character;
  std::string character_preset="classic",character_seed="1",character_marking="auto",character_accessory="auto";
  bool character_override=false;
  int companion_scale=100;
  bool companion_labels=true,companion_sleep=true;
  Layout layout;
  std::vector<std::optional<uint32_t>> colors;
  uint32_t graph_color=0xffc98b8b;
  uint32_t idle=0xdb272329,active=0xffc98b8b,ink=0xfff6f4f4,bg=0x00000000;
  std::vector<Binding> bindings;
  std::vector<SvgSpec> art_specs;
};
struct FrameTheme{
  uint32_t idle=0,active=0,graph=0,ink=0,surface=0,secondary=0,highlight=0;
  double amount=0;
  bool full=false;
};
struct RenderProfile {
  RenderSamples paint,upload,callback;
  uint64_t redraws=0,reused=0,texture_allocations=0,cache_hits=0,cache_misses=0,cache_bypassed=0,worker_frames=0;
  RenderSamples worker_paint,frame_age,model_age,worker_service,ready_age;
  uint64_t stale_frames=0,watchdog_fallbacks=0,paced_frames=0,urgent_requests=0;
  uint64_t deck_hits=0,deck_builds=0,hud_publications=0,hud_shared_views=0;
  uint64_t analytics_builds=0,analytics_views=0;
  uint64_t tick_submissions=0,render_submissions=0,deadline_ready=0,deadline_skips=0;
  void account(cairo_surface_t* surface){
    if(!surface)return;
    const auto stats=text_cache_stats(surface);
    cache_hits+=stats.hits;cache_misses+=stats.misses;cache_bypassed+=stats.bypassed;
  }
  void report_worker(const RasterMetrics& m){
    blog(LOG_INFO,"[jkps-profile] mailbox submitted=%llu started=%llu finished=%llu retired=%llu pending_replaced=%llu pending_invalidated=%llu published=%llu taken=%llu completed_replaced=%llu completed_invalidated=%llu failed=%llu",
      (unsigned long long)m.submitted,(unsigned long long)m.started,(unsigned long long)m.finished,(unsigned long long)m.retired,
      (unsigned long long)m.pending_replaced,(unsigned long long)m.pending_invalidated,(unsigned long long)m.published,(unsigned long long)m.taken,
      (unsigned long long)m.completed_replaced,(unsigned long long)m.completed_invalidated,(unsigned long long)m.failed);
    blog(LOG_INFO,"[jkps-profile] warmup attempts=%llu ready=%llu",(unsigned long long)m.warmup_attempts,(unsigned long long)m.warmed);
    blog(LOG_INFO,"[jkps-profile] cold startup_us=%.1f first_queue_us=%.1f first_paint_us=%.1f",
      m.startup_us,m.first_queue_us,m.first_paint_us);
    blog(LOG_INFO,"[jkps-profile] all_worker queue_p50_us=%.1f queue_p99_us=%.1f paint_p50_us=%.1f paint_p99_us=%.1f",
      m.queue.p50,m.queue.p99,m.paint.p50,m.paint.p99);
  }
  void report(bool companion,bool cached,cairo_surface_t* surface){
    account(surface);
    blog(LOG_INFO,"[jkps-profile] source=%s text_cache=%s redraws=%llu reused=%llu textures=%llu cache_hits=%llu cache_misses=%llu cache_bypassed=%llu",
      companion?"companion":"overlay",cached?"on":"off",(unsigned long long)redraws,(unsigned long long)reused,(unsigned long long)texture_allocations,
      (unsigned long long)cache_hits,(unsigned long long)cache_misses,(unsigned long long)cache_bypassed);
    auto log=[](const char* stage,const RenderSamples& values){
      auto v=values.summary();
      blog(LOG_INFO,"[jkps-profile] %s count=%llu retained=%zu p50_us=%.1f p95_us=%.1f p99_us=%.1f",
        stage,(unsigned long long)v.count,v.retained,v.p50,v.p95,v.p99);
    };
    log("paint",paint);log("upload",upload);log("callback",callback);
    if(worker_frames){log("worker_paint",worker_paint);log("frame_age",frame_age);log("model_age",model_age);log("worker_service",worker_service);log("ready_age",ready_age);}
    if(deadline_ready||deadline_skips)blog(LOG_INFO,"[jkps-profile] deadline qualified_renders=%llu deferrals=%llu",
      (unsigned long long)deadline_ready,(unsigned long long)deadline_skips);
    blog(LOG_INFO,"[jkps-profile] pacing stale=%llu watchdog=%llu deferred=%llu urgent=%llu",
         (unsigned long long)stale_frames,(unsigned long long)watchdog_fallbacks,
         (unsigned long long)paced_frames,(unsigned long long)urgent_requests);
  }
};
struct RenderState {
  bool companion=false,linked_live=false,cache_text=true,trails_only=false;
  std::string hud_message,hud_extra;
  TelemetryHealth telemetry_health;
  PracticeView practice_view;
  CompanionInput linked_state;
  CompanionReaction game_reaction;
  jkps::Time companion_since=-1,art_started=-1,paint_time=0,submitted_at=0;
  uint64_t serial=0;
  Settings cfg;
  FrameTheme theme;
  Model model;
  CaptureStatus capture_status;
  jkps::Time tablet_activity=-1;
  std::shared_ptr<const TosuSnapshot> telemetry;
  std::shared_ptr<const BeatmapArt> beatmap_art;
  std::vector<SvgPair> artwork;
  int w=1,h=1;
  // A projected HUD owns only presentation state. Its heavy data remains
  // in the immutable detached parent publication.
  std::shared_ptr<const RenderState> hud_parent;
  std::shared_ptr<const InputAnalyticsSummary> input_summary;
  std::shared_ptr<const ChartClockView> chart_view;
  const Model& model_view()const{return hud_parent?hud_parent->model:model;}
  const std::vector<SvgPair>& artwork_view()const{return hud_parent?hud_parent->artwork:artwork;}
  explicit RenderState(bool is_companion=false):companion(is_companion){}
  double artwork_fade(jkps::Time now)const{
    return beatmap_art?smoothstep((now-art_started)/400.):0.;
  }
  int key_area()const{
    return cfg.show_keys?cfg.layout.rows*(cfg.height+cfg.trail+cfg.gap)+cfg.gap:0;
  }
  int graph_area()const{return cfg.graph?cfg.graph_height+cfg.gap+20:0;}
  int rhythm_area()const{return cfg.rhythm?38+std::max(1,int(cfg.bindings.size()))*cfg.rhythm_row+cfg.gap+14:0;}
  int tosu_area()const{return cfg.tosu?112+cfg.gap:0;}
  int map_area()const{return cfg.map_view?118+cfg.gap:0;}
  int tablet_area()const{return cfg.tablet?cfg.tablet_height+36+cfg.gap:0;}
  int artwork_area()const{return cfg.artwork_mode!="off"?cfg.artwork_height+cfg.gap:0;}
  size_t pad_count()const{return std::count_if(cfg.bindings.begin(),cfg.bindings.end(),[](auto& b){return is_pad_name(b.name);});}
  size_t keyboard_count()const{return cfg.bindings.size()-pad_count();}
};
struct OverlayRasterPainter {
  RasterSurface raster;
  RasterFrame operator()(RenderState& job,std::vector<uint8_t> pixels);
};
using OverlayRasterWorker=RasterMailbox<RenderState,OverlayRasterPainter>;
struct Overlay : RenderState {
  ReactionTracker reactions;
  PracticeTracker practice;
  ClockBridge clock_bridge;
  int64_t chart_seen_at=-1;uint64_t chart_seen_epoch=0;
  std::shared_ptr<const TosuSnapshot> practice_seen;
  obs_source_t* source;
  const bool hud;
  std::string hud_link,hud_panel="stats";
  int hud_width=340;
  std::shared_ptr<const RenderState> hud_seen;
  jkps::Time hud_published_at=-1,health_sample_at=-1;
  bool health_subscribed=false,analytics_subscribed=false,peak_subscribed=false,encoder_subscribed=false;
  bool hud_changed=true;
  std::shared_ptr<CompanionFeed> feed;
  std::shared_ptr<CompanionFeed> linked_feed;
  std::string feed_id;
  bool feed_published=false;
  void set_hud_feed(std::shared_ptr<CompanionFeed> next){
    const bool wants_health=next&&hud_panel=="connection";
    const bool wants_analytics=next&&input_analytics_panel(hud_panel);
    const bool wants_peak=next&&hud_panel=="peak-history";
    const bool wants_encoder=next&&hud_panel=="encoder-motion";
    if(linked_feed==next){
      if(linked_feed&&(wants_health!=health_subscribed||wants_analytics!=analytics_subscribed||wants_peak!=peak_subscribed||wants_encoder!=encoder_subscribed)){
        std::lock_guard lock(linked_feed->mutex);
        if(wants_health!=health_subscribed){
          if(wants_health)++linked_feed->health_readers;
          else if(linked_feed->health_readers)--linked_feed->health_readers;
        }
        if(wants_analytics!=analytics_subscribed){
          if(wants_analytics)++linked_feed->analytics_readers;
          else if(linked_feed->analytics_readers)--linked_feed->analytics_readers;
        }
        if(wants_peak!=peak_subscribed){
          if(wants_peak)++linked_feed->peak_readers;
          else if(linked_feed->peak_readers)--linked_feed->peak_readers;
        }
        if(wants_encoder!=encoder_subscribed){
          if(wants_encoder)++linked_feed->encoder_readers;
          else if(linked_feed->encoder_readers)--linked_feed->encoder_readers;
        }
        health_subscribed=wants_health;analytics_subscribed=wants_analytics;peak_subscribed=wants_peak;encoder_subscribed=wants_encoder;
      }
      return;
    }
    if(linked_feed){
      std::lock_guard lock(linked_feed->mutex);
      if(health_subscribed&&linked_feed->health_readers)--linked_feed->health_readers;
      if(analytics_subscribed&&linked_feed->analytics_readers)--linked_feed->analytics_readers;
      if(peak_subscribed&&linked_feed->peak_readers)--linked_feed->peak_readers;
      if(encoder_subscribed&&linked_feed->encoder_readers)--linked_feed->encoder_readers;
      if(linked_feed->hud_readers&&--linked_feed->hud_readers==0)linked_feed->hud_snapshot.reset();
    }
    linked_feed=std::move(next);hud_seen.reset();health_subscribed=wants_health;analytics_subscribed=wants_analytics;peak_subscribed=wants_peak;encoder_subscribed=wants_encoder;
    if(linked_feed){std::lock_guard lock(linked_feed->mutex);++linked_feed->hud_readers;if(health_subscribed)++linked_feed->health_readers;if(analytics_subscribed)++linked_feed->analytics_readers;if(peak_subscribed)++linked_feed->peak_readers;if(encoder_subscribed)++linked_feed->encoder_readers;}
  }
  void invalidate_hud_feed(){
    hud_changed=true;
    if(feed){std::lock_guard lock(feed->mutex);feed->hud_snapshot.reset();}
  }
  void unregister_feed(){
    if(!feed)return;
    {std::lock_guard lock(feed->mutex);feed->live=false;feed->state={};feed->palette={};feed->hud_snapshot.reset();feed_published=false;}
    if(!feed_id.empty()){
      std::lock_guard lock(feed_registry_mutex);
      auto it=feed_registry.find(feed_id);
      if(it!=feed_registry.end()&&it->second.lock()==feed)feed_registry.erase(it);
      feed_id.clear();
    }
  }
  void register_feed(){
    if(companion||hud||!feed_id.empty())return;
    const char* uuid=obs_source_get_uuid(source);
    if(!uuid||!*uuid)return;
    feed_id=uuid;
    std::lock_guard lock(feed_registry_mutex);
    feed_registry[feed_id]=feed;
  }
  std::mutex mutex;
  CaptureWorker capture;
  jkps::Time reset_boundary=0;
  TosuPoller tosu_poller;
  ArtworkWorker art_worker;
  ArtRequest art_request;
  void clear_beatmap_art(){
    if(feed){std::lock_guard lock(feed->mutex);feed->palette={};}
    art_request={};art_worker.configure(art_request);beatmap_art.reset();art_started=-1;retire_raster();
  }
  bool visible=false,dirty=true;
  jkps::Time last_draw=-1,drawn_model_time=-1,last_render_callback=-1;
  int64_t drawn_average=-1;
  int tw=0,th=0;
  cairo_surface_t* surface=nullptr;
  std::unique_ptr<RenderProfile> profile;
  std::unique_ptr<CompanionRasterWorker> raster_worker;
  std::unique_ptr<OverlayRasterWorker> overlay_worker;
  bool force_sync=true,async_faulted=false,urgent=true,render_dispatch_only=false;
  RenderPacer pacer;
  CompanionSchedule companion_schedule;
  std::unique_ptr<CompanionDeckCache> deck_cache;
  bool cache_deck=true;
  void retire_raster(){
    if(raster_worker)raster_worker->invalidate();
    if(overlay_worker)overlay_worker->invalidate();
    pacer.invalidate();force_sync=true;dirty=true;urgent=true;
  }
  gs_texture_t* texture=nullptr;
  obs_hotkey_id reset_hotkey=OBS_INVALID_HOTKEY_ID;
  explicit Overlay(obs_source_t* s,bool is_companion=false,bool is_hud=false):RenderState(is_companion),source(s),hud(is_hud){
    if(!companion&&!hud)feed=std::make_shared<CompanionFeed>();
    if(const auto* env=std::getenv("JKPS_RENDER_PROFILE");env&&std::string_view(env)=="1")profile=std::make_unique<RenderProfile>();
    if(companion){
      if(const auto* env=std::getenv("JKPS_DISABLE_DECK_CACHE");env&&std::string_view(env)=="1")cache_deck=false;
      if(cache_deck)deck_cache=std::make_unique<CompanionDeckCache>();
      if(const auto* env=std::getenv("JKPS_ASYNC_COMPANION");env&&std::string_view(env)=="1")
      raster_worker=std::make_unique<CompanionRasterWorker>(bool(profile));}
    else if(const auto* env=std::getenv("JKPS_ASYNC_OVERLAY");!hud&&env&&std::string_view(env)=="1")
      overlay_worker=std::make_unique<OverlayRasterWorker>(bool(profile));
    if((raster_worker||overlay_worker)){
      if(const auto* env=std::getenv("JKPS_DEADLINE_RASTER");env&&std::string_view(env)=="1")pacer.enable_deadline(true);
    }
    if(const auto* env=std::getenv("JKPS_ASYNC_RENDER_DISPATCH");env&&std::string_view(env)=="1")render_dispatch_only=true;
    if(const auto* env=std::getenv("JKPS_DISABLE_TEXT_CACHE");env&&std::string_view(env)=="1")cache_text=false;
  }
  ~Overlay(){
    if(raster_worker)raster_worker->shutdown();
    if(overlay_worker)overlay_worker->shutdown();
    capture.shutdown();
    if(hud)set_hud_feed({});
    unregister_feed();
    if(reset_hotkey!=OBS_INVALID_HOTKEY_ID)obs_hotkey_unregister(reset_hotkey);
    obs_enter_graphics();if(texture)gs_texture_destroy(texture);obs_leave_graphics();
    if(profile){
      if(raster_worker)profile->report_worker(raster_worker->metrics());
      if(overlay_worker)profile->report_worker(overlay_worker->metrics());
      profile->report(companion,cache_text,surface);
      if(raster_worker||overlay_worker)blog(LOG_INFO,"[jkps-profile] raster_executor=%s",
        (raster_worker?raster_worker->shared_lane():overlay_worker->shared_lane())?"shared":"dedicated");
      if(raster_worker||overlay_worker)blog(LOG_INFO,"[jkps-profile] dispatch tick=%llu render=%llu",
        (unsigned long long)profile->tick_submissions,(unsigned long long)profile->render_submissions);
      if(hud||profile->hud_publications)blog(LOG_INFO,"[jkps-profile] hud publications=%llu shared_views=%llu",
        (unsigned long long)profile->hud_publications,(unsigned long long)profile->hud_shared_views);
      if(profile->analytics_builds||profile->analytics_views)blog(LOG_INFO,"[jkps-profile] analytics builds=%llu views=%llu",
        (unsigned long long)profile->analytics_builds,(unsigned long long)profile->analytics_views);
      if(companion)blog(LOG_INFO,"[jkps-profile] deck_cache=%s sync_hits=%llu sync_builds=%llu uploaded_worker_hits=%llu uploaded_worker_builds=%llu",
        cache_deck?"on":"off",(unsigned long long)(deck_cache?deck_cache->hits():0),
        (unsigned long long)(deck_cache?deck_cache->builds():0),(unsigned long long)profile->deck_hits,(unsigned long long)profile->deck_builds);
    }
    if(surface)cairo_surface_destroy(surface);
  }
  void reset(){
    std::lock_guard lock(mutex);
    reset_boundary=clock_ms();
    auto pending=capture.take();apply_capture(model,pending,reset_boundary);
    model.reset(reset_boundary);practice.reset();practice_seen.reset();practice_view={};invalidate_hud_feed();retire_raster();
  }
  void dimensions(){
    if(cfg.publish_only){w=h=1;return;}
    if(companion){w=360*cfg.companion_scale/100;h=320*cfg.companion_scale/100;return;}
    w=cfg.show_keys?cfg.layout.cols*(cfg.width+cfg.gap)+cfg.gap:1;
    if(cfg.stats)w=std::max(w,300);
    if(cfg.graph)w=std::max(w,240);
    if(cfg.rhythm || cfg.tosu || cfg.tablet || cfg.map_view || cfg.artwork_mode!="off")w=std::max(w,340);
    h=std::max(1,key_area()+graph_area()+rhythm_area()+tosu_area()+map_area()+tablet_area()+artwork_area()+(cfg.stats?64:0));
  }
  void prepare_art(bool force=false){
    artwork.resize(cfg.bindings.size());
    for(size_t i=0;i<artwork.size();++i){
      auto& spec=cfg.art_specs[i];auto& pair=artwork[i];
      int w=cfg.layout.slots[i].span*(cfg.width+cfg.gap)-cfg.gap;
      int h=cfg.height;
      if(!spec.replace){
        w=std::max(1,w-12);
        h=std::max(1,int(h*(spec.label?(cfg.counts?.40:.55):(cfg.counts?.57:.84))));
      }
      if(force || pair.spec!=spec || pair.width!=w || pair.height!=h)
        pair=prepare_svg(spec,w,h);
    }
    invalidate_hud_feed();retire_raster();
  }
  void configure_capture(){
    if(hud)return;
    CaptureConfig next;
    const bool mouse_requested=cfg.mouse_aim_capture&&obs_get_nix_platform()!=OBS_NIX_PLATFORM_WAYLAND;
    next.enabled=visible&&(!companion||cfg.companion_link.empty())&&
      (!cfg.bindings.empty()||(cfg.tablet&&!cfg.tablet_path.empty())||mouse_requested||
       (!cfg.encoder_path.empty()&&(cfg.encoder_codes[0]>=0||cfg.encoder_codes[1]>=0)));
    if(next.enabled){
      next.bindings=cfg.bindings;next.mouse_aim=mouse_requested;
      next.encoder_path=cfg.encoder_path;next.encoder_codes=cfg.encoder_codes;
      if(cfg.input_backend=="evdev"){
        next.keyboard_backend=KeyboardBackend::Evdev;
        next.keyboard_path=cfg.keyboard_path;next.mouse_path=cfg.mouse_path;
      }else if(cfg.input_backend!="auto"||obs_get_nix_platform()==OBS_NIX_PLATFORM_WAYLAND)
        next.keyboard_backend=KeyboardBackend::Disabled;
      if(pad_count()){next.pad_index=cfg.pad_path.empty()?cfg.pad_index:0;next.pad_path=cfg.pad_path;next.pad_threshold=cfg.pad_threshold;}
      if(cfg.tablet)next.tablet_path=cfg.tablet_path;
    }
    const auto now=clock_ms();
    if(capture.configure(std::move(next))){
      model.release_all(now);reset_boundary=now;
      practice.gap();practice_view=practice.view();
      capture_status={};tablet_activity=-1;dirty=true;
    }
  }

};
FrameTheme resolve_theme(const RenderState& o,jkps::Time now){
  const auto& s=o.cfg;
  FrameTheme t{s.idle,s.active,s.graph_color,s.ink,0xff202020,0xff353535,s.active};
  if(!o.beatmap_art||(!s.artwork_palette&&!s.artwork_full_theme))return t;
  t.amount=o.artwork_fade(now)*s.artwork_strength/100.;
  if(t.amount<=0)return t;
  const auto blend=[&](uint32_t a,uint32_t b){
    return mix_oklab(a,(b&0xffffffu)|(a&0xff000000u),t.amount);
  };
  if(!s.artwork_full_theme){
    t.active=blend(s.active,o.beatmap_art->accent);t.graph=blend(s.graph_color,o.beatmap_art->accent);
    return t;
  }
  t.full=true;
  auto p=o.beatmap_art->theme;
  t.idle=blend(s.idle,p.secondary);t.active=blend(s.active,p.accent);
  t.graph=blend(s.graph_color,p.highlight);t.ink=blend(s.ink,p.text);
  t.surface=mix_oklab(0xff202020,p.surface,t.amount);
  t.secondary=mix_oklab(0xff353535,p.secondary,t.amount);t.highlight=blend(s.active,p.highlight);
  return t;
}
void panel_theme(cairo_t* c,const RenderState& o,double x,double y,double w,double h){
  if(!o.theme.full||w<=0||h<=0)return;
  rgba(c,o.theme.surface,o.theme.amount);
  rounded(c,x,y,w,h,6);cairo_fill(c);
}
struct KeyLabelTheme{uint32_t ink;std::optional<uint32_t> backing;};
KeyLabelTheme key_label_theme(const RenderState& o,uint32_t color,bool uncertain){
  if(!o.theme.full)return {o.cfg.ink,{}};
  // A translucent, outlined, or custom silhouette is not an opaque reference surface.
  // Use a small opaque label backing instead of claiming contrast against an unknown scene.
  if(uncertain || (color>>24)!=255){
    auto back=color|0xff000000u;
    return {contrast_ink(back),back};
  }
  const auto preferred=o.theme.ink|0xff000000u;
  return {contrast_ratio(color,preferred)>=4.5?preferred:contrast_ink(color),{}};
}
void draw_cover(cairo_t* c,const BeatmapArt& art,bool blurred,double x,double y,double w,double h,double alpha){
  if(w<=0||h<=0||alpha<=0)return;
  auto& bytes=blurred?art.blurred:art.pixels;
  int iw=blurred?art.blur_width:art.width,ih=blurred?art.blur_height:art.height;
  if(iw<=0||ih<=0||bytes.size()!=size_t(iw)*ih)return;
  auto* image=cairo_image_surface_create_for_data(reinterpret_cast<unsigned char*>(const_cast<uint32_t*>(bytes.data())),CAIRO_FORMAT_ARGB32,iw,ih,iw*4);
  if(cairo_surface_status(image)==CAIRO_STATUS_SUCCESS){
    double scale=std::max(w/iw,h/ih);
    cairo_save(c);cairo_rectangle(c,x,y,w,h);cairo_clip(c);
    cairo_translate(c,x+(w-iw*scale)/2,y+(h-ih*scale)/2);cairo_scale(c,scale,scale);
    cairo_set_source_surface(c,image,0,0);cairo_pattern_set_filter(cairo_get_source(c),CAIRO_FILTER_BILINEAR);
    cairo_pattern_set_extend(cairo_get_source(c),CAIRO_EXTEND_PAD);
    cairo_paint_with_alpha(c,alpha);cairo_restore(c);
  }
  cairo_surface_destroy(image);
}
void artwork_backdrop(cairo_t* c,RenderState& o,double x,double y,double w,double h){
  if(!o.cfg.artwork_backdrop||!o.beatmap_art||w<=0||h<=0)return;
  cairo_save(c);rounded(c,x,y,w,h,6);cairo_clip(c);
  draw_cover(c,*o.beatmap_art,true,x,y,w,h,(o.theme.full?.12:.30)*o.artwork_fade(o.paint_time));
  cairo_restore(c);
}
double press_strength(const Key& key,jkps::Time now,int duration){
  if(key.down)return 1.;
  if(duration<=0 || key.released_at<0)return 0.;
  return std::clamp(1.-static_cast<double>(now-key.released_at)/duration,0.,1.);
}
void paint_graph(cairo_t* c,RenderState& o){
  auto& s=o.cfg;
  std::array<uint64_t,Model::rate_history_capacity> scratch;
  const auto values=o.model_view().rate_history_into(s.graph_seconds,scratch);
  const auto peak=*std::max_element(values.begin(),values.end());
  const double scale=std::max(5.,std::ceil(static_cast<double>(peak)/5.)*5.);
  const double left=std::max(8,s.gap),right=o.w-left;
  const double top=o.key_area()+18,bottom=top+s.graph_height;
  const auto px=[&](size_t i){return left+(right-left)*i/(values.size()-1);};
  const auto py=[&](uint64_t v){return bottom-(bottom-top)*v/scale;};
  cairo_set_line_width(c,1);
  for(int i=0;i<=2;++i){
    rgba(c,o.theme.ink,.15);
    const double y=top+(bottom-top)*i/2;
    cairo_move_to(c,left,y);cairo_line_to(c,right,y);cairo_stroke(c);
  }
  cairo_move_to(c,left,bottom);
  for(size_t i=0;i<values.size();++i)cairo_line_to(c,px(i),py(values[i]));
  cairo_line_to(c,right,bottom);cairo_close_path(c);
  rgba(c,o.theme.graph,.20);cairo_fill(c);
  cairo_move_to(c,px(0),py(values[0]));
  for(size_t i=1;i<values.size();++i)cairo_line_to(c,px(i),py(values[i]));
  cairo_set_line_width(c,2);cairo_set_line_join(c,CAIRO_LINE_JOIN_ROUND);
  rgba(c,o.theme.graph);cairo_stroke(c);
  rgba(c,o.theme.graph);cairo_arc(c,right,py(values.back()),3,0,6.2831853);cairo_fill(c);
  text(c,"KPS  ·  "+std::to_string(s.graph_seconds)+"s  ·  0–"+std::to_string(static_cast<uint64_t>(scale)),
    left,o.key_area(),static_cast<int>(right-left),12,o.theme.ink,false,s.font);
}
void paint_rhythm(cairo_t* c,RenderState& o){
  auto& s=o.cfg;auto& history=o.model_view().rhythm;
  double top=o.key_area()+o.graph_area(),plot_top=top+38;
  double left=std::max(48,s.gap+44),right=o.w-std::max(8,s.gap);
  double span=s.rhythm_seconds*1000.;
  auto now=o.model_view().now;double bottom=plot_top+std::max(1,int(s.bindings.size()))*s.rhythm_row;
  const auto xpos=[&](double t){return right-(now-t)*(right-left)/span;};
  auto metrics=s.rhythm_holds?RhythmMetrics{}:history.metrics(now);
  char line[160];
  if(s.rhythm_holds){
    size_t held=std::count_if(o.model_view().keys.begin(),o.model_view().keys.end(),[](auto& k){return k.down;});
    std::snprintf(line,sizeof line,"HELD INPUTS  %zu / %zu",held,o.model_view().keys.size());
  }else if(metrics.intervals)std::snprintf(line,sizeof line,"TAP INTERVAL  %.0f ms   ·   MAD %.0f ms",metrics.median,metrics.jitter);
  else std::snprintf(line,sizeof line,"TAP INTERVAL  —   ·   MAD —");
  text(c,line,4,top,o.w-8,13,o.theme.ink,true,s.font);
  if(s.rhythm_holds)std::snprintf(line,sizeof line,"HOLD DURATION   ·   %d s",s.rhythm_seconds);
  else if(s.chart_clock){
    const auto state=o.chart_view?o.chart_view->state:ChartClockState::Waiting;
    std::snprintf(line,sizeof line,"Chart estimate · %s",chart_clock_label(state));
  }else if(s.reference_bpm>0 && history.anchor>=0){
    if(history.last>=0 && now-history.last<=2000)
      std::snprintf(line,sizeof line,"Reference %d BPM × %d   ·   %+.0f ms",s.reference_bpm,s.subdivision,history.grid_offset(history.group,s.reference_bpm,s.subdivision));
    else std::snprintf(line,sizeof line,"Reference %d BPM × %d",s.reference_bpm,s.subdivision);
  }else if(s.reference_bpm>0)std::snprintf(line,sizeof line,"Reference %d BPM × %d   ·   waiting for tap",s.reference_bpm,s.subdivision);
  else std::snprintf(line,sizeof line,"INPUT TIMELINE   ·   %d s",s.rhythm_seconds);
  text(c,line,4,top+17,o.w-8,11,o.theme.ink,false,s.font);
  cairo_save(c);
  cairo_rectangle(c,left,plot_top,right-left,bottom-plot_top);cairo_clip(c);
  cairo_set_line_width(c,1);
  for(size_t i=0;i<s.bindings.size();++i){
    double y=plot_top+i*s.rhythm_row;
    rgba(c,o.theme.ink,i%2?.065:.025);cairo_rectangle(c,left,y,right-left,s.rhythm_row);cairo_fill(c);
    rgba(c,o.theme.ink,.10);cairo_move_to(c,left,y+s.rhythm_row);cairo_line_to(c,right,y+s.rhythm_row);cairo_stroke(c);
  }
  if(!s.rhythm_holds && s.chart_clock && o.chart_view && o.chart_view->tick_count){
    for(size_t i=0;i<o.chart_view->tick_count;++i){
      const auto& tick=o.chart_view->ticks[i];
      const auto a=xpos(tick.host.lo),b=xpos(tick.host.hi);
      rgba(c,o.theme.graph,tick.major?.18:.08);
      cairo_rectangle(c,a,plot_top,std::max(1.,b-a),bottom-plot_top);cairo_fill(c);
      rgba(c,o.theme.graph,tick.major?.45:.20);
      const auto x=(a+b)/2;cairo_move_to(c,x,plot_top);cairo_line_to(c,x,bottom);cairo_stroke(c);
    }
  }else if(!s.rhythm_holds && !s.chart_clock && s.reference_bpm>0 && history.anchor>=0){
    const double step=60000./s.reference_bpm/s.subdivision;
    const auto first=static_cast<int64_t>(std::ceil((now-span-history.anchor)/step));
    const auto last=static_cast<int64_t>(std::floor((now-history.anchor)/step));
    for(auto i=first;i<=last;++i){
      double x=xpos(history.anchor+i*step);
      rgba(c,o.theme.ink,i%s.subdivision==0?.32:.12);
      cairo_move_to(c,x,plot_top);cairo_line_to(c,x,bottom);cairo_stroke(c);
    }
  }else{
    for(int sec=0;sec<=s.rhythm_seconds;++sec){
      double x=right-sec*(right-left)/s.rhythm_seconds;
      rgba(c,o.theme.ink,.17);cairo_move_to(c,x,plot_top);cairo_line_to(c,x,bottom);cairo_stroke(c);
    }
  }
  if(s.rhythm_holds){
    for(size_t i=0;i<o.model_view().keys.size();++i){
      auto accent=i<s.colors.size()&&s.colors[i]?*s.colors[i]:o.theme.active;
      rgba(c,accent);
      for(auto h:o.model_view().keys[i].holds){
        const auto end=h.end<0?now:h.end;
        if(end<now-span)continue;
        const double start=std::max(left,xpos(h.start)),stop=std::min(right,xpos(end));
        if(stop<start)continue;
        rounded(c,std::min(start,right-2),plot_top+i*s.rhythm_row+2,std::max(2.,stop-start),std::max(2,s.rhythm_row-4),2);
        cairo_fill(c);
      }
    }
  }else for(const auto& hit:history.hits){
    if(hit.time<now-span || hit.lane>=s.bindings.size())continue;
    auto accent=hit.lane<s.colors.size()&&s.colors[hit.lane]?*s.colors[hit.lane]:o.theme.active;
    rgba(c,accent);
    double x=xpos(hit.time),y=plot_top+hit.lane*s.rhythm_row;
    rounded(c,x-1.5,y+2,3.,std::max(2,s.rhythm_row-4),1.5);cairo_fill(c);
  }
  cairo_restore(c);
  for(size_t i=0;i<s.bindings.size();++i)
    text(c,s.bindings[i].label,2,plot_top+i*s.rhythm_row,left-4,std::clamp(s.rhythm_row-2,8,12),o.theme.ink,false,s.font);
  text(c,"−"+std::to_string(s.rhythm_seconds)+"s",int(left)-8,bottom,42,10,o.theme.ink,false,s.font);
  text(c,"NOW",int(right)-32,bottom,40,10,o.theme.ink,false,s.font);
}
void paint_tosu(cairo_t* c,RenderState& o){
  auto& s=o.cfg;
  const double top=o.key_area()+o.graph_area()+o.rhythm_area();
  auto& data=o.telemetry;
  if(!data){
    text(c,"osu! · waiting for local "+s.telemetry_name(),4,top+12,o.w-8,15,o.theme.ink,true,s.font);
    text(c,s.telemetry_provider==TelemetryProvider::AppBridge?"Waiting for ruleset sender / private socket":"127.0.0.1:"+std::to_string(s.telemetry_port()),4,top+40,o.w-8,12,o.theme.ink,false,s.font);
    return;
  }
  auto& t=*data;
  auto heading=t.native?std::string(t.context.mode==4?"Groove Coaster":"Music Diver"):t.title.empty()?std::string("osu!"):t.title;
  if(t.native){if(t.native->replay)heading+=" · Replay";if(t.native->paused)heading+=" · Paused";}
  if(!t.artist.empty())heading=t.artist+" — "+heading;
  if(!t.mods.empty() && t.mods!="NM")heading+=" ["+t.mods+"]";
  if(t.bpm)heading+=" · "+std::to_string(int(std::lround(*t.bpm)))+" BPM";
  text(c,heading,4,top+1,o.w-8,15,o.theme.ink,true,s.font);
  if(!t.playing){text(c,s.telemetry_name()+" connected · not playing",4,top+25,o.w-8,12,o.theme.ink,false,s.font);return;}
  auto fmt=[](std::optional<double> value,const char* format){
    if(!value)return std::string("—");
    char buffer[40];std::snprintf(buffer,sizeof buffer,format,*value);return std::string(buffer);
  };
  if(t.native){
    const auto& n=*t.native;
    text(c,fmt(t.combo,"%.0fx")+"   "+fmt(t.accuracy,"%.2f%%")+"   "+fmt(t.score,"%.0f"),4,top+22,o.w-8,13,o.theme.ink,true,s.font);
    const double left=12,w=std::max(0,o.w-24);
    rgba(c,o.theme.ink,.15);rounded(c,left,top+44,w,8,3);cairo_fill(c);
    if(n.health>0){rgba(c,o.theme.active);rounded(c,left,top+44,w*n.health,8,3);cairo_fill(c);}
    text(c,"HEALTH "+fmt(n.health*100,"%.0f%%")+" · MISS "+fmt(t.misses,"%.0f")+(n.fever?" · FEVER":"")+(n.kiai?" · KIAI":""),4,top+55,o.w-8,10,o.theme.ink,false,s.font);
    const int keys=t.context.mode==4?2:8;const double cell=w/keys;
    for(int i=0;i<keys;++i){rgba(c,(n.input_mask&(uint64_t(1)<<i))?o.theme.active:o.theme.ink,(n.input_mask&(uint64_t(1)<<i))?1.:.15);rounded(c,left+i*cell,top+74,std::max(0.,cell-3),12,3);cairo_fill(c);}
    text(c,"ACTIVE INPUTS · "+std::to_string(n.judged_count)+" judged",4,top+91,o.w-8,10,o.theme.ink,false,s.font);
    return;
  }
  std::string metrics=fmt(t.combo,"%.0fx")+"   "+fmt(t.accuracy,"%.2f%%")+"   "+fmt(t.pp,"%.0f pp")+"   "+fmt(t.ur,"%.0f UR");
  text(c,metrics,4,top+22,o.w-8,13,o.theme.ink,true,s.font);
  double left=12,right=o.w-12,center=(left+right)/2,mid=top+65;
  rgba(c,o.theme.ink,.15);rounded(c,left,top+43,right-left,41,5);cairo_fill(c);
  cairo_set_line_width(c,1);rgba(c,o.theme.ink,.6);cairo_move_to(c,center,top+43);cairo_line_to(c,center,top+84);cairo_stroke(c);
  for(size_t i=0;i<t.errors.size();++i){
    const auto error=t.errors[i];const double x=center+std::clamp(error/150.,-1.,1.)*(right-left-4)/2;
    rgba(c,error<0?0xffe2bd80:0xffb5a5ec,.22+.78*(i+1)/t.errors.size());
    cairo_rectangle(c,x-1,mid-14,2,28);cairo_fill(c);
  }
  text(c,"EARLY    ·    HIT ERRORS (±150 ms)    ·    LATE",4,top+86,o.w-8,10,o.theme.ink,false,s.font);
  if(t.progress){
    rgba(c,o.theme.ink,.12);rounded(c,left,top+103,right-left,4,2);cairo_fill(c);
    if(*t.progress>0){rgba(c,o.theme.active);rounded(c,left,top+103,(right-left)* *t.progress,4,2);cairo_fill(c);}
  }
}
void paint_extra_hud(cairo_t* c,RenderState& o){
  const auto& s=o.cfg;const auto& panel=o.hud_extra;
  panel_theme(c,o,0,0,o.w,o.h);
  auto line=[&](const std::string& value,double y,int px=13,bool strong=false){
    text(c,value,6,y,o.w-12,px,o.theme.ink,strong,s.font);
  };
  auto fmt=[](std::optional<double> value,const char* format){
    if(!value)return std::string("—");
    char buffer[48];std::snprintf(buffer,sizeof buffer,format,*value);return std::string(buffer);
  };
  if(panel=="chart-timing"){
    const auto view=o.hud_parent?o.hud_parent->chart_view:o.chart_view;
    line("CHART CLOCK · CONDITIONAL",2,13,true);
    if(!s.chart_clock||!view){line("Enable chart clock on the linked overlay",25,12);return;}
    const auto& v=*view;
    line(chart_clock_label(v.state),22,12,true);
    line(v.assumed_age_ms?"Assumed sample age ≤ "+std::to_string(v.assumed_age_ms)+" ms":"Sample age unknown · physical only",39,11);
    auto range=[](std::optional<ClockRange> a,const char* format){
      if(!a)return std::string("—");
      char b[96];std::snprintf(b,sizeof b,format,a->lo,a->hi);return std::string(b);
    };
    line("Map clock "+range(v.rate,"%.3f–%.3f×")+" · Provider BPM "+fmt(v.reported_bpm,"%.0f"),56,11);
    line("Host beat "+range(v.beat_ms,"%.1f–%.1f ms")+" · Grid ×"+std::to_string(v.subdivision),73,11);
    line("Physical tap vs grid "+range(v.grid_offset_ms,"%+.0f…%+.0f ms"),90,12,true);
    if(v.begin>=0&&v.end>=v.begin){
      line("Covered "+fmt((v.end-v.begin)/1000.,"%.1f s")+" · "+std::to_string(v.rhythm.presses)+" taps"+(v.rhythm.truncated?" · capped":""),111,11);
      line("Chords "+std::to_string(v.rhythm.chords)+" · Stream "+std::to_string(v.rhythm.longest_stream)+
        " · Gaps ≤ "+std::to_string(v.policy.stream_gap_ms)+" ms",129,11);
    }else line("Waiting for a stable, covered chart segment",111,11);
    line("No game judgment or audio synchronization",151,10);
    return;
  }
  if(panel=="encoder-motion"){
    line("RELATIVE ENCODER MOTION",2,13,true);
    const auto& samples=o.hud_parent?o.hud_parent->capture_status.relative:o.capture_status.relative;
    const auto now=o.model_view().now;
    for(size_t side=0;side<samples.size();++side){
      const double y=24+76*side;
      const auto view=relative_display(samples[side],now);
      const bool selected=!s.encoder_path.empty()&&s.encoder_codes[side]>=0&&
        (side==0||s.encoder_codes[side]!=s.encoder_codes[0]);
      const char* name=selected?libevdev_event_code_get_name(EV_REL,s.encoder_codes[side]):nullptr;
      const char* state="UNAVAILABLE";
      switch(view.state){
        case RelativeDisplayState::ready:state="READY · NO REPORT";break;
        case RelativeDisplayState::idle:state="IDLE";break;
        case RelativeDisplayState::negative:state="NEGATIVE";break;
        case RelativeDisplayState::positive:state="POSITIVE";break;
        case RelativeDisplayState::balanced:state="BALANCED REPORT";break;
        default:if(!selected)state="DISABLED";break;
      }
      const bool moving=view.state==RelativeDisplayState::negative||view.state==RelativeDisplayState::positive||view.state==RelativeDisplayState::balanced;
      const int half=o.w/2;
      text(c,std::string(side?"R · ":"L · ")+(name?name:"—"),6,y,half-10,11,o.theme.ink,true,s.font);
      text(c,state,half,y,half-6,11,moving?o.theme.active:o.theme.ink,true,s.font);
      const bool valid=view.state!=RelativeDisplayState::unavailable;
      text(c,valid?std::to_string(view.net):"—",6,y+17,half-12,18,o.theme.ink,true,s.font);
      text(c,valid?std::to_string(view.travel):"—",half+6,y+17,half-12,18,o.theme.ink,true,s.font);
      text(c,"NET COUNTS",6,y+38,half-12,10,o.theme.ink,false,s.font);
      text(c,"TOTAL TRAVEL",half+6,y+38,half-12,10,o.theme.ink,false,s.font);
      line(view.rate_valid?"Rate "+fmt(view.rate,"%+.1f")+" counts/s (latest packet)":"Rate —",y+53,11);
      if(side==0){rgba(c,o.theme.ink,.14);cairo_rectangle(c,6,y+72,o.w-12,1);cairo_fill(c);}
    }
    return;
  }
  if(panel=="practice"){
    const auto& v=o.hud_parent?o.hud_parent->practice_view:o.practice_view;
    line("PRACTICE · PHYSICAL INPUT",2,13,true);
    auto row=[&](const PracticeStats& stats,double y){
      const int cell=o.w/3;
      text(c,std::to_string(stats.presses),6,y,cell-12,18,o.theme.ink,true,s.font);
      text(c,std::to_string(stats.peak1),cell+6,y,cell-12,18,o.theme.ink,true,s.font);
      text(c,fmt(stats.peak3/3.,"%.1f"),2*cell+6,y,cell-12,18,o.theme.ink,true,s.font);
      for(int i=0;i<3;++i)text(c,i==0?"PRESSES":i==1?"PEAK 1S":"PEAK 3S / S",i*cell+6,y+22,cell-12,10,o.theme.ink,false,s.font);
      line(stats.pairs?fmt(100.*stats.switches/stats.pairs,"%.0f%%")+" lane switches · "+std::to_string(stats.pairs)+" pairs":"Lane switches · no qualifying pairs",y+40,11);
    };
    line("SESSION",23,12,true);row(v.session,40);
    line(v.active?(v.eligible?"ATTEMPT · OBSERVED START":"ATTEMPT · PARTIAL"):(v.has_attempt?"LAST OBSERVED ATTEMPT":"ATTEMPT · NOT OBSERVED"),108,12,true);
    row(v.attempt,126);
    line("Map records · "+std::to_string(v.completed)+" results observed",191,12,true);
    line("Peak 1s "+std::to_string(v.best.peak1)+"  ·  Peak 3s "+fmt(v.best.peak3/3.,"%.1f")+"/s",209,12);
    line(s.practice_attempts?">20–250 ms lane transitions · in-memory records":"Enable attempt tracking on the parent",231,11);
    return;
  }
  if(panel=="peak-history"){
    const auto values=o.model_view().peak_history();
    const auto peak=*std::max_element(values.begin(),values.end());
    line("PEAK KPS HISTORY · 5 MIN",2,13,true);
    line("Window peak "+std::to_string(peak)+"  ·  Session "+std::to_string(o.model_view().peak),23,13);
    const double left=8,right=o.w-8,top=48,bottom=o.h-24;
    const auto scale=std::max(5.,std::ceil(double(peak)/5.)*5.);
    for(int i=0;i<=2;++i){
      const double y=top+(bottom-top)*i/2;
      rgba(c,o.theme.ink,.15);cairo_set_line_width(c,1);cairo_move_to(c,left,y);cairo_line_to(c,right,y);cairo_stroke(c);
    }
    // One vertical bar per elapsed-second slot; max-pool adjacent
    // slots if the requested width is narrower than the history.
    const size_t columns=std::min(values.size(),size_t(std::max(1,o.w-16)));
    const double dx=(right-left)/columns;
    rgba(c,o.theme.graph);
    for(size_t i=0;i<columns;++i){
      const auto begin=i*values.size()/columns,end=(i+1)*values.size()/columns;
      const auto v=*std::max_element(values.begin()+begin,values.begin()+end);
      if(v)cairo_rectangle(c,left+i*dx,bottom-(bottom-top)*v/scale,std::max(1.,dx-.25),(bottom-top)*v/scale);
    }
    cairo_fill(c);
    line("Each second's rolling peak · latest at right",o.h-18,11);
    return;
  }
  if(input_analytics_panel(panel)){
    // The normal linked path reuses the parent's immutable summary.
    // The fallback serves detached presentation previews only.
    const auto& m=o.model_view();
    const auto* shared=o.hud_parent?o.hud_parent->input_summary.get():o.input_summary.get();
    std::optional<InputAnalyticsSummary> fallback;
    if(!shared){fallback=m.analytics_summary(s.analytics_policy);shared=&*fallback;}
    const auto& policy=shared->policy;
    const auto& a=shared->rhythm;
    const auto seconds=std::to_string(policy.window_ms/1000)+" s";
    const std::string window=a.truncated?seconds+" · capped samples":"Last "+seconds;
    if(panel=="rate-comparison"){
      const auto& rate=shared->rate;
      line("INPUT RATE · ROLLING / SENSITIVE",2,13,true);
      const int half=o.w/2;
      text(c,std::to_string(m.kps())+" KPS",6,24,half-12,20,o.theme.ink,true,s.font);
      text(c,fmt(rate.sensitive,"%.1f")+" est.",half+6,24,half-12,20,o.theme.ink,true,s.font);
      text(c,"1 second",6,48,half-12,11,o.theme.ink,false,s.font);
      text(c,"Up to 2.5 seconds",half+6,48,half-12,11,o.theme.ink,false,s.font);
      const double scale=std::max(1.,*std::max_element(rate.sensitive_lanes.begin(),rate.sensitive_lanes.end()));
      for(size_t i=0;i<s.bindings.size();++i){
        const double y=69+i*32;
        const int label_width=std::clamp(o.w/5,48,100);
        const int track=o.w-label_width-14;
        text(c,s.bindings[i].label,6,y,label_width-8,12,o.theme.ink,true,s.font);
        text(c,std::to_string(rate.lanes[i])+" / "+fmt(rate.sensitive_lanes[i],"%.1f"),label_width,y,track,12,o.theme.ink,false,s.font);
        rgba(c,o.theme.ink,.12);rounded(c,label_width,y+17,track,5,2);cairo_fill(c);
        if(rate.sensitive_lanes[i]>0){rgba(c,o.theme.active);rounded(c,label_width,y+17,track*rate.sensitive_lanes[i]/scale,5,2);cairo_fill(c);}
      }
      line(rate.truncated?"Retained samples capped · estimates incomplete":"Physical presses · estimate is not a count",o.h-18,11);
    }else if(panel=="lane-holds"){
      bool truncated=false;
      const int label_width=std::clamp(o.w/5,48,100);
      for(size_t i=0;i<s.bindings.size();++i){
        const auto& h=shared->holds[i];truncated|=h.truncated;
        const double y=26+i*46;
        const auto count=h.completed.count;
        const auto& key=m.keys[i];
        const auto value=count?fmt(h.completed.mean,"%.0f ms"):"—";
        const auto spread=count>1?fmt(h.completed.sd(),"%.0f ms"):"—";
        text(c,s.bindings[i].label,6,y,label_width-8,13,o.theme.ink,true,s.font);
        text(c,"Mean "+value+" · SD "+spread,label_width,y,o.w-label_width-6,12,o.theme.ink,false,s.font);
        const int track=o.w-label_width-8;
        rgba(c,o.theme.ink,.12);rounded(c,label_width,y+18,track,7,3);cairo_fill(c);
        if(h.occupied){
          rgba(c,i<s.colors.size()&&s.colors[i]?*s.colors[i]:o.theme.active);
          rounded(c,label_width,y+18,track*std::clamp(double(h.occupied)/policy.window_ms,0.,1.),7,3);cairo_fill(c);
        }
        std::string status=std::to_string(count)+" complete · max "+(count?std::to_string(h.longest)+" ms":"—");
        if(key.down)status+=" · "+std::string(h.observed_current?"held ":"tracked ")+std::to_string(h.current)+" ms";
        text(c,status,label_width,y+27,o.w-label_width-6,10,o.theme.ink,false,s.font);
      }
      line("HOLD STATS · "+seconds+(truncated?" · capped":""),2,13,true);
      line("Bar: tracked down time / "+seconds,28+s.bindings.size()*46,11);
    }else if(panel=="lane-balance"){
      line("INPUT BALANCE · "+window,2,13,true);
      const int label_width=std::clamp(o.w/5,48,100);
      for(size_t i=0;i<s.bindings.size();++i){
        const double y=27+i*24;
        const auto count=a.lanes[i];
        const double fraction=a.presses?double(count)/a.presses:0.;
        text(c,s.bindings[i].label,6,y,label_width-8,12,o.theme.ink,true,s.font);
        const auto width=o.w-label_width-90;
        rgba(c,o.theme.ink,.12);rounded(c,label_width,y+4,width,11,3);cairo_fill(c);
        if(count){
          rgba(c,i<s.colors.size()&&s.colors[i]?*s.colors[i]:o.theme.active);
          rounded(c,label_width,y+4,width*fraction,11,3);cairo_fill(c);
        }
        char label[48];std::snprintf(label,sizeof label,"%u · %.0f%%",count,fraction*100);
        text(c,label,o.w-84,y,80,12,o.theme.ink,false,s.font);
      }
      line(std::to_string(a.presses)+" observed presses",28+s.bindings.size()*24,11);
    }else if(panel=="lane-cadence"){
      line("LANE CADENCE · "+window,2,13,true);
      const int label_width=std::clamp(o.w/5,48,100);
      for(size_t i=0;i<s.bindings.size();++i){
        const auto& t=a.cadence[i];
        const double y=27+i*34;
        text(c,s.bindings[i].label,6,y,label_width-8,13,o.theme.ink,true,s.font);
        const std::string mean=t.count?fmt(t.mean,"%.0f ms"):"—";
        const std::string spread=t.count>1?fmt(t.sd(),"%.0f ms"):"—";
        text(c,mean+" · SD "+spread,label_width,y,o.w-label_width-6,13,o.theme.ink,false,s.font);
        text(c,std::to_string(t.count)+" gaps ≤ "+std::to_string(policy.cadence_ms)+" ms",label_width,y+16,o.w-label_width-6,10,o.theme.ink,false,s.font);
      }
      line("Press-to-press · same lane",28+s.bindings.size()*34,11);
    }else if(panel=="streams"){
      line("STREAM ACTIVITY · "+window,2,13,true);
      const int cell=o.w/3;
      const std::string values[]={std::to_string(a.current_stream),std::to_string(a.longest_stream),
        a.current_stream?fmt(a.stream_rate,"%.1f"):"—"};
      const char* labels[]={"CURRENT GROUPS","LONGEST RUN","GROUPS / S"};
      for(int i=0;i<3;++i){
        text(c,values[i],i*cell+5,27,cell-10,23,o.theme.ink,true,s.font);
        text(c,labels[i],i*cell+5,54,cell-10,10,o.theme.ink,false,s.font);
      }
      rgba(c,o.theme.ink,.12);rounded(c,8,75,o.w-16,10,3);cairo_fill(c);
      if(a.current_stream&&a.longest_stream){
        rgba(c,o.theme.active);rounded(c,8,75,(o.w-16)*double(a.current_stream)/a.longest_stream,10,3);cairo_fill(c);
      }
      line(std::to_string(policy.stream_min)+"+ groups · gaps ≤ "+std::to_string(policy.stream_gap_ms)+" ms",91,11);
    }else if(panel=="chords"){
      line("CHORD ACTIVITY · "+window,2,13,true);
      line(std::to_string(a.chords)+" chords  /  "+std::to_string(a.groups)+" groups",27,17,true);
      line("Widest "+std::to_string(a.widest)+" lanes  ·  "+std::to_string(policy.chord_ms)+" ms grouping",51);
      const double fraction=a.groups?double(a.chords)/a.groups:0.;
      rgba(c,o.theme.ink,.12);rounded(c,8,75,o.w-16,10,3);cairo_fill(c);
      if(fraction){rgba(c,o.theme.active);rounded(c,8,75,(o.w-16)*fraction,10,3);cairo_fill(c);}
      line(std::to_string(a.repeats)+" same-lane consecutive presses",91,11);
    }else if(panel=="activity-map"){
      line("INPUT ACTIVITY MAP · "+window,2,13,true);
      const double cell=std::min(74.,double(o.w-16)/std::max(1,s.layout.cols)),row=46.;
      const double left=(o.w-cell*s.layout.cols)/2,top=25;
      const unsigned peak=*std::max_element(a.lanes.begin(),a.lanes.end());
      // A recent distinct-lane group connects spatial slot centers.
      // This is input geometry only, not a chart or a physical device map.
      if(a.recent_chord){
        double cx=0,cy=0;unsigned count=0;
        for(size_t i=0;i<s.layout.slots.size();++i)if(a.recent_chord&(uint32_t(1)<<i)){
          const auto& slot=s.layout.slots[i];cx+=left+(slot.x+slot.span*.5)*cell;
          cy+=top+(slot.y+.5)*row;++count;
        }
        if(count>1){
          cx/=count;cy/=count;
          rgba(c,o.theme.active,.8);cairo_set_line_width(c,3);
          for(size_t i=0;i<s.layout.slots.size();++i)if(a.recent_chord&(uint32_t(1)<<i)){
            const auto& slot=s.layout.slots[i];
            cairo_move_to(c,cx,cy);cairo_line_to(c,left+(slot.x+slot.span*.5)*cell,top+(slot.y+.5)*row);
          }
          cairo_stroke(c);
        }
      }
      for(size_t i=0;i<s.layout.slots.size();++i){
        const auto& slot=s.layout.slots[i];const double x=left+slot.x*cell+3,y=top+slot.y*row+3;
        const double w=slot.span*cell-6,h=row-6;
        const auto accent=i<s.colors.size()&&s.colors[i]?*s.colors[i]:o.theme.active;
        const double heat=peak?double(a.lanes[i])/peak:0.;
        rgba(c,o.theme.idle);rounded(c,x,y,w,h,5);cairo_fill(c);
        if(heat>0){rgba(c,accent,.12+.65*heat);rounded(c,x,y,w,h,5);cairo_fill(c);}
        if(m.keys[i].down||(a.recent_chord&(uint32_t(1)<<i))){
          rgba(c,accent);cairo_set_line_width(c,2);rounded(c,x+1,y+1,w-2,h-2,4);cairo_stroke(c);
        }
        text(c,s.bindings[i].label,x+3,y+3,w-6,11,o.theme.ink,true,s.font);
        text(c,std::to_string(a.lanes[i]),x+3,y+19,w-6,11,o.theme.ink,false,s.font);
      }
      line("Relative lane activity · links: latest chord",top+row*s.layout.rows+5,11);
    }else if(panel=="consistency"){
      line("GROUP INTERVALS · "+window,2,13,true);
      const auto& g=a.group_gaps;
      line(g.count?"Mean "+fmt(g.mean,"%.1f ms")+" · SD "+(g.count>1?fmt(g.sd(),"%.1f ms"):"—"):"Waiting for interval samples",26,14,true);
      const double left=10,top=54,height=57,cell=(o.w-20)/9.;
      const unsigned peak=*std::max_element(a.gap_bins.begin(),a.gap_bins.end());
      for(size_t i=0;i<a.gap_bins.size();++i){
        const double x=left+i*cell;
        rgba(c,o.theme.ink,.10);rounded(c,x+2,top,cell-4,height,3);cairo_fill(c);
        if(peak&&a.gap_bins[i]){
          const double h=height*double(a.gap_bins[i])/peak;
          rgba(c,o.theme.active);rounded(c,x+2,top+height-h,cell-4,h,3);cairo_fill(c);
        }
      }
      text(c,"0 ms",left,114,cell*3,10,o.theme.ink,false,s.font);
      text(c,"200",left+4*cell,114,cell*2,10,o.theme.ink,false,s.font);
      text(c,"400+",left+8*cell-4,114,cell+5,10,o.theme.ink,false,s.font);
      line(std::to_string(g.count)+" gaps ≤ "+std::to_string(policy.stream_gap_ms)+" ms · bins 50 ms",133,11);
    }else{
      line("INPUT BURSTS · "+window,2,13,true);
      const int cell=o.w/3;
      const unsigned counts[]={a.recent250,a.peak250,a.presses};
      const std::string labels[]={"NOW / "+std::to_string(policy.burst_ms)+" ms","PEAK / "+std::to_string(policy.burst_ms)+" ms","TOTAL / "+seconds};
      for(int i=0;i<3;++i){
        text(c,std::to_string(counts[i]),i*cell+5,27,cell-10,23,o.theme.ink,true,s.font);
        text(c,labels[i],i*cell+5,54,cell-10,10,o.theme.ink,false,s.font);
      }
      const double fraction=a.peak250?double(a.recent250)/a.peak250:0.;
      rgba(c,o.theme.ink,.12);rounded(c,8,75,o.w-16,10,3);cairo_fill(c);
      if(fraction){rgba(c,o.theme.active);rounded(c,8,75,(o.w-16)*fraction,10,3);cairo_fill(c);}
      line("Physical inputs · not chart judgments",91,11);
    }
    return;
  }
  if(panel=="connection"){
    const auto& h=o.telemetry_health;
    const char* phase="Disabled";
    switch(h.phase){
      case TelemetryPhase::Connecting:phase="Connecting";break;
      case TelemetryPhase::Streaming:phase=s.telemetry_provider==TelemetryProvider::AppBridge?"Unix socket · data received":"WebSocket · data received";break;
      case TelemetryPhase::Polling:phase="HTTP polling · data received";break;
      case TelemetryPhase::Waiting:phase="Waiting for data";break;
      default:break;
    }
    line(s.telemetry_name()+" · "+phase,3,15,true);
    line("Valid observations "+std::to_string(h.accepted)+"   ·   Repeats "+std::to_string(h.duplicates),29);
    line("Attempts "+std::to_string(h.attempts)+"   ·   Failures "+std::to_string(h.failures),50);
    line(h.retry_ms?"Retry interval "+std::to_string(h.retry_ms/1000)+" s":"Local provider · shared session",72,11);
    return;
  }
  if(!o.telemetry){line("Waiting for local "+s.telemetry_name(),16,14,true);return;}
  const auto& t=*o.telemetry;
  if(panel=="metadata"){
    if(t.native){line(t.context.mode==4?"Groove Coaster":"Music Diver",1,16,true);line("Native ruleset · "+fmt(t.map_time_ms,"%.0f ms"),23);line("Beatmap metadata unavailable",45);return;}
    line(t.title.empty()?"Beatmap unavailable":t.title,1,16,true);
    line(t.artist.empty()?"Artist —":t.artist,23);
    line((t.difficulty.empty()?"Difficulty —":t.difficulty)+"  ·  "+(t.mapper.empty()?"Mapper —":t.mapper),45);
    line(fmt(t.stars,"%.2f stars")+"   ·   "+fmt(t.bpm,"%.0f BPM")+"   ·   "+fmt(t.map_combo,"%.0fx map combo"),68,12);
  }else if(panel=="judgments"){
    if(t.native){line("Score "+fmt(t.score,"%.0f")+"  ·  "+fmt(t.combo,"%.0fx"),1,13,true);line(std::to_string(t.native->judged_count)+" judged  ·  "+fmt(t.misses,"%.0f")+" missed",29);line("Accuracy "+fmt(t.accuracy,"%.2f%%"),50);return;}
    line("Score "+fmt(t.score,"%.0f")+"   ·   Best "+fmt(t.best_combo,"%.0fx"),1,13,true);
    const std::optional<double> values[]={t.hit300,t.hit100,t.hit50,t.misses,t.geki,t.katu,t.slider_breaks,t.combo};
    const char* labels[]={"300","100","50","MISS","GEKI","KATU","SLIDER BREAK","COMBO"};
    for(int i=0;i<8;++i){
      int x=(i%4)*o.w/4,y=24+(i/4)*40,cell=o.w/4;
      text(c,fmt(values[i],"%.0f"),x+2,y,cell-4,16,o.theme.ink,true,s.font);
      text(c,labels[i],x+2,y+19,cell-4,10,o.theme.ink,false,s.font);
    }
  }else if(panel=="timing-summary"){
    const auto h=hit_error_stats(t.errors);
    line("RECENT HIT ERRORS · "+std::to_string(h.count)+" samples",2,13,true);
    if(!h.count){line("Timing samples unavailable",30);return;}
    line("Mean "+fmt(h.mean,"%+.1f ms")+"   ·   SD "+fmt(h.deviation,"%.1f ms"),25,14,true);
    const double x=8,w=o.w-16,y=50;
    double at=x;
    for(auto [count,color]:{std::pair{h.early,0xffe2bd80u},std::pair{h.center,0xffb5c9b9u},std::pair{h.late,0xffb5a5ecu}}){
      const double span=w*count/h.count;
      if(span>0){rgba(c,color);cairo_rectangle(c,at,y,span,12);cairo_fill(c);}at+=span;
    }
    line(std::to_string(h.early)+" early  ·  "+std::to_string(h.center)+" zero  ·  "+std::to_string(h.late)+" late",69,12);
  }
}
void paint_map(cairo_t* c,RenderState& o){
  auto& s=o.cfg;const auto top=o.key_area()+o.graph_area()+o.rhythm_area()+o.tosu_area();
  const double left=12,right=o.w-12,yt=top+21,yb=top+69;
  auto& data=o.telemetry;
  if(s.telemetry_provider==TelemetryProvider::AppBridge){
    text(c,"NATIVE RHYTHM · BEAT / AUDIO",4,top,o.w-8,12,o.theme.ink,true,s.font);
    if(!data||!data->native){text(c,"Waiting for AppBridge",4,top+37,o.w-8,12,o.theme.ink,false,s.font);return;}
    const auto& n=*data->native;const double width=std::max(0.,right-left),half=width/2;
    auto bar=[&](double x,double y,double w,double v){
      rgba(c,o.theme.ink,.15);rounded(c,x,y,w,9,3);cairo_fill(c);
      if(v>0){rgba(c,o.theme.active);rounded(c,x,y,w*v,9,3);cairo_fill(c);}
    };
    bar(left,top+23,std::max(0.,half-4),n.beat);
    bar(left+half,top+23,std::max(0.,half-4),n.phase);
    text(c,"BEAT",left,top+35,half-4,10,o.theme.ink,false,s.font);
    text(c,"PHASE",left+half,top+35,half-4,10,o.theme.ink,false,s.font);
    if(n.has_audio){
      const double values[]={n.energy,n.bass,n.mids,n.highs,n.onset};
      const char* labels[]={"ENERGY","BASS","MIDS","HIGHS","ONSET"};
      const double cell=width/5;
      for(int i=0;i<5;++i){bar(left+i*cell,top+62,std::max(0.,cell-4),values[i]);text(c,labels[i],left+i*cell,top+76,cell-4,10,o.theme.ink,false,s.font);}
    }else text(c,"Audio features unavailable",4,top+62,o.w-8,11,o.theme.ink,false,s.font);
    text(c,n.kiai?"KIAI · sampled rule state":"Sampled ruleset features · not playback latency",4,top+100,o.w-8,10,o.theme.ink,false,s.font);
    return;
  }
  text(c,"BEATMAP · DIFFICULTY / TIMING",4,top,o.w-8,12,o.theme.ink,true,s.font);
  rgba(c,o.theme.ink,.08);rounded(c,left,yt,right-left,yb-yt,5);cairo_fill(c);
  if(!data){text(c,"Waiting for "+s.telemetry_name(),4,top+37,o.w-8,12,o.theme.ink,false,s.font);return;}
  auto& t=*data;
  const auto length=t.map_length_ms.value_or(t.strain.empty()?0.:t.strain.back().time);
  if(t.strain.size()>1 && length>0){
    double peak=0;
    for(auto p:t.strain)if(p.time<=length)peak=std::max(peak,p.value);
    peak=std::max(peak,1e-9);
    const auto x=[&](double ms){return left+std::clamp(ms/length,0.,1.)*(right-left);};
    const auto y=[&](double v){return yb-3-std::clamp(v/peak,0.,1.)*(yb-yt-6);};
    cairo_save(c);rounded(c,left,yt,right-left,yb-yt,5);cairo_clip(c);
    cairo_move_to(c,x(t.strain.front().time),yb);
    double last=left;
    for(auto p:t.strain){if(p.time>length)break;last=x(p.time);cairo_line_to(c,last,y(p.value));}
    cairo_line_to(c,last,yb);cairo_close_path(c);rgba(c,o.theme.graph,.32);cairo_fill(c);
    bool first=true;
    for(auto p:t.strain){if(p.time>length)break;
      if(first){cairo_move_to(c,x(p.time),y(p.value));first=false;}else cairo_line_to(c,x(p.time),y(p.value));}
    rgba(c,o.theme.graph,.9);cairo_set_line_width(c,1.5);cairo_stroke(c);
    if(t.playing && t.map_time_ms){
      double at=x(*t.map_time_ms);
      rgba(c,o.theme.ink,.95);cairo_set_line_width(c,2);cairo_move_to(c,at,yt);cairo_line_to(c,at,yb);cairo_stroke(c);
    }
    cairo_restore(c);
  }else text(c,"Difficulty data unavailable",4,top+36,o.w-8,11,o.theme.ink,false,s.font);
  const double st=top+76,sb=top+98;
  rgba(c,o.theme.ink,.09);rounded(c,left,st,right-left,sb-st,4);cairo_fill(c);
  if(!t.playing||!t.map_time_ms){
    text(c,"Waiting for playback position",4,top+81,o.w-8,10,o.theme.ink,false,s.font);
  }else if(t.timing.empty()){
    text(c,"Timing points unavailable from provider",4,top+81,o.w-8,10,o.theme.ink,false,s.font);
  }else{
    const double now=*t.map_time_ms,start=now-4000;
    auto ticks=map_ticks(t.timing,start,now,s.subdivision);
    cairo_save(c);rounded(c,left,st,right-left,sb-st,4);cairo_clip(c);
    for(auto tick:ticks){
      double x=left+(tick.time-start)/4000*(right-left);
      rgba(c,tick.major?o.theme.active:o.theme.ink,tick.major?.95:.30);cairo_set_line_width(c,tick.major?2:1);
      cairo_move_to(c,x,tick.major?st+2:st+9);cairo_line_to(c,x,sb-2);cairo_stroke(c);
    }
    rgba(c,o.theme.ink);cairo_set_line_width(c,2);cairo_move_to(c,right-1,st);cairo_line_to(c,right-1,sb);cairo_stroke(c);
    cairo_restore(c);
  }
  text(c,"LAST 4s OF MAP TIME   ·   NOW",4,top+101,o.w-8,10,o.theme.ink,false,s.font);
}
void paint_tablet(cairo_t* c,RenderState& o){
  auto& cfg=o.cfg;auto state=o.capture_status.tablet;
  double top=o.key_area()+o.graph_area()+o.rhythm_area()+o.tosu_area()+o.map_area();
  text(c,o.capture_status.tablet_ready?"TABLET · POSITION / PRESSURE":"TABLET · select a readable pen device",4,top,o.w-8,12,o.theme.ink,true,cfg.font);
  double x=12,y=top+22,w=o.w-52,h=cfg.tablet_height;
  rgba(c,o.theme.ink,.08);rounded(c,x,y,w,h,8);cairo_fill(c);
  rgba(c,o.theme.ink,.22);cairo_set_line_width(c,1);
  rounded(c,x,y,w,h,8);cairo_stroke(c);
  for(int i=1;i<4;++i){
    cairo_move_to(c,x+w*i/4,y);cairo_line_to(c,x+w*i/4,y+h);
    cairo_move_to(c,x,y+h*i/4);cairo_line_to(c,x+w,y+h*i/4);
  }cairo_stroke(c);
  if(state.present){
    cairo_save(c);rounded(c,x,y,w,h,8);cairo_clip(c);
    rgba(c,o.theme.active,state.touch?1:.5);
    cairo_arc(c,x+state.x*w,y+state.y*h,4+state.pressure*7,0,6.2831853);cairo_fill(c);cairo_restore(c);
  }
  rgba(c,o.theme.ink,.12);rounded(c,x+w+10,y,20,h,6);cairo_fill(c);
  if(state.pressure>0){
    double bar=h*state.pressure;rgba(c,o.theme.active);rounded(c,x+w+10,y+h-bar,20,bar,6);cairo_fill(c);
  }
  text(c,state.present?std::to_string(int(state.pressure*100+.5))+"% pressure":(o.capture_status.tablet_ready?"Pen out of proximity":"Device unavailable"),4,y+h+3,o.w-8,10,o.theme.ink,false,cfg.font);
}
void paint_now_playing(cairo_t* c,RenderState& o){
  auto& s=o.cfg;
  double top=o.key_area()+o.graph_area()+o.rhythm_area()+o.tosu_area()+o.map_area()+o.tablet_area();
  const double h=s.artwork_height,w=o.w;
  cairo_save(c);rounded(c,0,top,w,h,std::min(s.radius,12));cairo_clip(c);
  if(s.artwork_mode=="image"){
    if(o.beatmap_art)draw_cover(c,*o.beatmap_art,false,0,top,w,h,o.artwork_fade(o.paint_time));
    else text(c,"Artwork unavailable",4,top+h/2-7,o.w-8,13,o.theme.ink,false,s.font);
    cairo_restore(c);return;
  }
  auto card_surface=o.theme.full?((o.theme.surface&0xffffffu)|(uint32_t(std::lround(232+23*o.theme.amount))<<24)):0xe8202020u;
  auto card_ink=o.theme.full?mix_oklab(0xfff6f6f6,o.beatmap_art->theme.text,o.theme.amount):0xfff6f6f6u;
  rgba(c,card_surface);cairo_paint(c);
  if(o.beatmap_art)draw_cover(c,*o.beatmap_art,true,0,top,w,h,(.42-.26*(o.theme.full?o.theme.amount:0.))*o.artwork_fade(o.paint_time));
  const double thumb=std::min(h-16.,w*.36);
  cairo_save(c);rounded(c,8,top+8,thumb,thumb,7);cairo_clip(c);
  rgba(c,o.theme.full?o.theme.secondary:0xff353535);cairo_paint(c);
  if(o.beatmap_art)draw_cover(c,*o.beatmap_art,false,8,top+8,thumb,thumb,o.artwork_fade(o.paint_time));
  cairo_restore(c);
  const double x=thumb+17;const int tw=std::max(1,int(w-x-8));
  auto* t=o.telemetry?&*o.telemetry:nullptr;
  text(c,t&&!t->title.empty()?t->title:"Waiting for beatmap",x,top+h*.14,tw,std::clamp(int(h*.18),13,22),card_ink,true,s.font);
  text(c,t?t->artist:"",x,top+h*.39,tw,std::clamp(int(h*.13),10,15),card_ink,false,s.font);
  std::string detail=t?t->difficulty:"";
  if(t&&t->bpm){if(!detail.empty())detail+=" · ";detail+=std::to_string(int(std::lround(*t->bpm)))+" BPM";}
  text(c,detail,x,top+h*.62,tw,std::clamp(int(h*.11),10,14),card_ink,false,s.font);
  rgba(c,o.theme.full?o.theme.highlight:o.theme.active,.90);rounded(c,x,top+h-10,tw*(t&&t->progress?*t->progress:1.),3,1.5);cairo_fill(c);
  cairo_restore(c);
}
void paint_trail_fx(cairo_t* c,const Settings& s,const Key& key,size_t lane,
                    jkps::Time now,double x,double edge,double w,uint32_t accent){
  if(s.trail<=0||s.trail_fx=="off"||s.trail_strength==0||key.trails.empty())return;
  const double strength=s.trail_strength/100.,h=s.trail;
  const double inset=std::min(5.,w*.12),inner=w-2*inset;
  cairo_save(c);cairo_translate(c,x,edge);cairo_scale(c,1,s.trail_down?1:-1);
  cairo_rectangle(c,0,0,w,h);cairo_clip(c);
  const auto fill=[&](double left,double top,double width,double height,double radius,double alpha){
    if(height<=0||width<=0||alpha<=0)return;
    rgba(c,accent,std::clamp(alpha*strength,0.,1.));
    rounded(c,left,top,width,height,radius);cairo_fill(c);
  };
  const bool particles=s.trail_fx=="particles"||s.trail_fx=="sparks";
  const size_t limit=particles?16:32;
  // Most recent edges first; bounded draw cost at high input rates.
  size_t drawn=0;
  for(auto it=key.trails.rbegin();it!=key.trails.rend()&&drawn<limit;++it){
    auto t=*it;
    if(particles){
      double p=double(now-t.start)/s.duration;
      if(p<0||p>=1)continue;
      ++drawn;
      for(int i=0;i<s.trail_density;++i){
        auto part=trail_particle(t.start,lane,i,p);
        double px=part.x*w,py=part.distance*h;
        if(s.trail_fx=="sparks"){
          double sw=std::min(3.,w*.08)*part.size;
          double sh=std::min(16.,h*.18)*part.size*(.5+p);
          fill(px-sw/2,py,sw,sh,sw/2,part.alpha);
        }else{
          double r=std::min({5.,w*.085,h*.10})*part.size;
          rgba(c,accent,part.alpha*strength);
          cairo_arc(c,px,py,r,0,6.283185307);cairo_fill(c);
        }
      }
      continue;
    }
    if(s.trail_fx=="release_rings"){
      auto pulse=release_ring(t,now,s.duration);
      if(!pulse)continue;
      ++drawn;
      const double rx=std::max(1.,inner*(.10+.38*pulse->distance));
      const double ry=std::max(1.,std::min(h*.12,9.)*(.4+pulse->distance));
      const double y=ry+pulse->distance*std::max(0.,h-2*ry);
      cairo_save(c);cairo_translate(c,w/2,y);cairo_scale(c,rx,ry);
      rgba(c,accent,pulse->alpha*strength);cairo_set_line_width(c,.17);
      cairo_arc(c,0,0,1,0,6.283185307);cairo_stroke(c);cairo_restore(c);
      continue;
    }
    if(s.trail_fx=="inertia"||s.trail_fx=="echo"){
      const double size=std::min(h*.14,12.);
      if(s.trail_fx=="inertia"){
        auto pulse=inertia_pulse(t.start,now,s.duration);
        if(!pulse)continue;
        ++drawn;
        const double y=pulse->distance*(h-size);
        const double tail=std::min(y,h*.18);
        // A fast launch, slowing head and a short fading wake.
        for(int i=0;i<3;++i){
          const double width=inner*(.38+.16*i);
          fill((w-width)/2,y-tail*(i+1)/3,width,size+tail*(i+1)/3,6,pulse->alpha*(i==0?.8:.18));
        }
      }else{
        const auto pulses=echo_pulses(t.start,now,s.duration,s.trail_density);
        if(!pulses.count)continue;
        ++drawn;
        for(int i=pulses.count-1;i>=0;--i){
          const auto& pulse=pulses.items[i];
          const double width=inner*(.82-.06*i);
          fill((w-width)/2,pulse.distance*(h-size),width,size,4,pulse.alpha);
        }
      }
      continue;
    }
    auto span=trail_span(t,now,s.duration,s.trail);
    if(!span)continue;
    ++drawn;
    double a=span->near,b=span->far,len=b-a;
    double opacity=s.trail_fade?std::clamp(1.-a/h,.12,1.):.9;
    const auto centered=[&](double top,double width,double height,double radius,double alpha){
      fill((w-width)/2,top,width,height,radius,alpha);
    };
    if(s.trail_fx=="note"){
      auto note=note_trail(t,now,s.duration,s.trail);
      if(note){
        centered(a,inner*.22,len,3,opacity*.75);
        const double cap=std::min(8.,std::max(2.,h*.08));
        if(note->head)centered(std::max(a,b-cap),inner*.86,std::min(cap,len),3,opacity);
        if(note->tail)centered(a,inner*.58,std::min(cap*.55,len),2,opacity*.7);
      }
    }else if(s.trail_fx=="ghost"){
      // Separate echoes follow both short taps and sustained holds.
      double extent=std::min(h-a,std::max(len,std::min(h*.30,8.*s.trail_density)));
      int count=std::clamp(s.trail_density,1,8);
      double step=extent/count;
      for(int i=0;i<count;++i){
        double p=double(i)/count;
        centered(a+i*step,inner*(.92-.35*p),std::max(1.,step*.60),s.radius,
          opacity*(.75-.50*p));
      }
    }else if(s.trail_fx=="segmented"){
      int count=std::clamp(int(std::ceil(len/std::max(4.,h/(s.trail_density*3.)))),1,24);
      double step=len/count;
      for(int i=0;i<count;++i)
        centered(a+i*step,inner*.83,std::max(1.,step-2),2,opacity);
    }else if(s.trail_fx=="smear"){
      double extent=std::min(h-a,std::max(len,h*.16));
      rgba(c,accent,opacity*.9*strength);
      cairo_move_to(c,w/2-inner*.46,a);
      cairo_line_to(c,w/2+inner*.46,a);
      cairo_curve_to(c,w/2+inner*.30,a+extent*.35,w/2+inner*.12,a+extent*.8,w/2,a+extent);
      cairo_curve_to(c,w/2-inner*.12,a+extent*.8,w/2-inner*.30,a+extent*.35,w/2-inner*.46,a);
      cairo_close_path(c);cairo_fill(c);
    }else if(s.trail_fx=="ribbon"){
      double extent=std::min(h-a,std::max(len,3.));
      // Soft edge/core layering; no off-screen blur allocation.
      centered(a,inner*.76,extent,8,opacity*.20);
      centered(a,inner*.54,extent,6,opacity*.50);
      centered(a,inner*.25,extent,4,opacity*.82);
    }else if(s.trail_fx=="wave"){
      double extent=std::min(h-a,std::max(len,h*.18));
      int samples=std::clamp(3*s.trail_density,3,24);
      auto half=[&](double p){
        return inner*(.19+.14*std::sin(6.283185307*(p*1.5+a/h)))*(1-.55*p);
      };
      rgba(c,accent,opacity*.84*strength);
      cairo_move_to(c,w/2-half(0),a);
      for(int i=1;i<=samples;++i){double p=double(i)/samples;cairo_line_to(c,w/2-half(p),a+p*extent);}
      for(int i=samples;i>=0;--i){double p=double(i)/samples;cairo_line_to(c,w/2+half(p),a+p*extent);}
      cairo_close_path(c);cairo_fill(c);
    }else if(s.trail_fx=="fuzz"){
      // The same age/lane/press always gives the same continuous shape.
      // Limit path complexity; do not randomly regenerate on each frame.
      const int samples=std::clamp(4*s.trail_density,4,32);
      const auto center=[&](double p){return w/2+inner*.28*fuzz_offset(t.start,lane,p,s.trail_density);};
      const double half=inner*.15;
      rgba(c,accent,opacity*.9*strength);
      cairo_move_to(c,center(a/h)-half,a);
      for(int i=1;i<=samples;++i){double y=a+len*i/samples;cairo_line_to(c,center(y/h)-half,y);}
      for(int i=samples;i>=0;--i){double y=a+len*i/samples;cairo_line_to(c,center(y/h)+half,y);}
      cairo_close_path(c);cairo_fill(c);
    }else if(s.trail_fx=="tremolo"){
      // Oscillating intensity across the trail's timestamp axis.
      const int count=std::clamp(int(std::ceil(len/h*s.trail_density*12)),1,96);
      const double step=len/count;
      for(int i=0;i<count;++i)
        centered(a+i*step,inner*.76,step,0,opacity*tremolo_alpha((a+(i+.5)*step)/h,s.trail_density));
    }else if(s.trail_fx=="glow"){
      double extent=std::min(h-a,std::max(len,h*.10));
      // Several cheap nested translucent bands approximate a glow.
      centered(a,inner,extent,10,opacity*.12);
      centered(a,inner*.75,extent,8,opacity*.18);
      centered(a,inner*.46,extent,6,opacity*.35);
      centered(a,inner*.18,extent,3,opacity*.88);
    }
  }
  cairo_restore(c);
}
ReactionSample reaction_sample(const std::shared_ptr<const TosuSnapshot>& snapshot){
  if(!snapshot)return {};
  const auto& s=*snapshot;
  return {s.context.activity,s.native?s.native->session:s.art_key,s.continuity,s.map_time_ms,s.combo,s.misses,s.slider_breaks,s.in_break};
}
void update_reaction(Overlay& o,const ReactionSample& sample,jkps::Time now){
  auto next=o.reactions.observe(o.cfg.companion_reactions?sample:ReactionSample{},now,o.cfg.reaction_policy);
  if(next!=o.game_reaction){o.game_reaction=next;o.dirty=true;o.urgent=true;}
}
CompanionInput companion_input(const RenderState& o,jkps::Time now){
  CompanionInput result;
  const auto theme=resolve_theme(o,now);
  result.layout=o.cfg.layout;result.deck=o.cfg.companion_deck;result.accent=theme.active;
  result.last_activity=o.model.last_hold_edge;result.axes=o.capture_status.axes;result.relative=o.capture_status.relative;
  const auto& tablet=o.capture_status.tablet;
  result.pointer={o.capture_status.tablet_ready,tablet.present,tablet.touch,tablet.x,tablet.y,tablet.pressure,o.tablet_activity};
  result.aim=o.cfg.companion_aim;result.mouse=o.capture_status.mouse;
  result.game=reaction_sample(o.telemetry);
  result.lanes.reserve(o.cfg.bindings.size());
  for(size_t i=0;i<o.cfg.bindings.size();++i){
    const auto& key=o.model.keys[i];
    result.lanes.push_back({o.cfg.bindings[i].label,i<o.cfg.colors.size()&&o.cfg.colors[i]?*o.cfg.colors[i]:theme.active,key.down,key.pressed_at});
    if(result.deck=="drums"){
      const auto strike=observed_strike(key);
      result.lanes.back().prior_press=strike.prior;
      result.lanes.back().strike_observed=strike.valid;
    }
  }
  return result;
}
bool hud_motion_pending(const RenderState& current,const RenderState& previous){
  const auto& s=current.cfg;const auto& m=current.model;const auto& old=previous.model;
  if(m.total!=old.total||m.peak!=old.peak||m.kps()!=old.kps()||
     int64_t(m.average()*10+.5)!=int64_t(old.average()*10+.5))return true;
  if(m.last_press>=0&&old.now/100!=m.now/100&&old.now<=m.last_press+s.graph_seconds*1000+1100)return true;
  if(m.rhythm.anchor>=0&&s.reference_bpm>0)return true;
  if(m.rhythm.last>=0&&old.now<=m.rhythm.last+s.rhythm_seconds*1000+100)return true;
  if(m.last_hold_edge>=0&&old.now<=m.last_hold_edge+s.rhythm_seconds*1000+100)return true;
  if(current.beatmap_art&&old.now<current.art_started+400)return true;
  for(const auto& key:old.keys){
    if(key.down)return true;
    if(s.release_ms>0&&key.released_at>=0&&old.now<key.released_at+s.release_ms)return true;
    const auto edge=press_pulse_animation(s.animation)?key.pressed_at:std::max(key.pressed_at,key.released_at);
    if(s.animation_strength>0&&s.animation!="none"&&edge>=0&&old.now<edge+s.animation_ms)return true;
    if(s.trail>0&&s.trail_strength>0&&std::any_of(key.trails.begin(),key.trails.end(),[&](auto& trail){
      return trail_redraw_needed(trail,old.now,s.duration,s.trail_fx);
    }))return true;
  }
  return false;
}
void publish_feed(Overlay& o,jkps::Time now){
  if(!o.feed)return;
  if(o.feed.use_count()==1){
    if(o.feed_published){
      std::lock_guard lock(o.feed->mutex);o.feed->live=false;o.feed->state={};
      o.feed->hud_snapshot.reset();o.feed_published=false;
    }
    return;
  }
  auto state=companion_input(o,now);
  std::lock_guard lock(o.feed->mutex);
  o.feed->state=std::move(state);o.feed->live=true;o.feed_published=true;
  if(o.feed->hud_readers&&(o.hud_changed||!o.feed->hud_snapshot||
     (o.feed->analytics_readers&&!o.feed->hud_snapshot->input_summary)||
     (o.feed->encoder_readers&&relative_display_changed(o.feed->hud_snapshot->capture_status.relative,o.capture_status.relative,
       o.feed->hud_snapshot->model.now,o.model.now))||
     (o.feed->peak_readers&&now/1000!=o.feed->hud_snapshot->model.now/1000&&
       !o.feed->hud_snapshot->model.peak_buckets.empty())||
     (now-o.hud_published_at>=33&&(hud_motion_pending(o,*o.feed->hud_snapshot)||
       (o.feed->analytics_readers&&now/100!=o.feed->hud_snapshot->model.now/100&&
        (!o.feed->hud_snapshot->model.rhythm.hits.empty()||
         std::any_of(o.feed->hud_snapshot->model.keys.begin(),o.feed->hud_snapshot->model.keys.end(),
                     [](const auto& k){return !k.holds.empty();}))))))){
    // One detached model snapshot for all panel subscribers; never expose
    // live OBS state, device ownership, or mutable Cairo objects.
    auto detached=std::make_shared<RenderState>(static_cast<const RenderState&>(o));
    if(o.feed->analytics_readers){
      detached->input_summary=std::make_shared<const InputAnalyticsSummary>(o.model.analytics_summary(o.cfg.analytics_policy));
      if(o.profile)++o.profile->analytics_builds;
    }
    o.feed->hud_snapshot=std::move(detached);
    o.hud_published_at=now;o.hud_changed=false;
    if(o.profile)++o.profile->hud_publications;
  }
}
CompanionInput companion_view(const RenderState& o,jkps::Time now){
  auto input=o.cfg.companion_link.empty()?companion_input(o,now):o.linked_state;
  // Linked sources inherit raw input, not another source's presentation.
  input.aim=o.cfg.companion_aim;input.analog=o.cfg.companion_analog;input.relative_enabled=o.cfg.companion_relative;
  input.counts_per_turn=o.cfg.encoder_counts;
  input.appearance=o.cfg.companion_appearance;input.finish=o.cfg.companion_finish;
  input.fingers=o.cfg.companion_fingers;input.expression=o.cfg.companion_expression;
  input.finger_map=o.cfg.companion_finger_map;
  input.reaction=o.cfg.companion_reactions?o.game_reaction:CompanionReaction{};
  if(input.aim.device==AimDevice::Mouse)input.pointer=input.mouse;
  return input;
}
CompanionRasterJob companion_job(const Overlay& o){
  const auto& s=o.cfg;CompanionRasterJob job;
  job.now=o.model.now;job.since=o.companion_since;
  const bool linked=!s.companion_link.empty();
  job.character=s.character;job.input=companion_view(o,job.now);
  job.labels=s.companion_labels;job.sleep=s.companion_sleep;job.unavailable=linked&&!o.linked_live;
  job.font=s.font;job.width=o.w;job.height=o.h;job.background=s.bg;job.cache_text=o.cache_text;job.cache_deck=o.cache_deck;
  return job;
}
void companion_paint(cairo_t* c,RenderState& o,CompanionDeckCache* cache){
  const auto& s=o.cfg;const auto now=o.model.now;
  const bool linked=!s.companion_link.empty();
  const auto in=companion_view(o,now);
  render_companion(c,s.character,in,now,o.companion_since,s.companion_labels,s.companion_sleep,s.font,o.w,o.h,linked&&!o.linked_live,cache);
}
// A single taiko input surface, not four decorative keycaps. The
// original grid remains the source of lane identity, trails and counts.
bool taiko_drum_layout(const RenderState& o){
  const auto& s=o.cfg;
  if(s.style!="taiko-drum"||!taiko_layout(s.layout,s.bindings))return false;
  // An explicit SVG overrides the specialized surface, consistently in
  // both idle and pressed states.
  for(const auto& art:o.artwork_view())if(art.idle||art.pressed)return false;
  return true;
}
void paint_taiko_drum(cairo_t* c,const RenderState& o){
  const auto& s=o.cfg;const auto& m=o.model_view();
  const double span=4*(s.width+s.gap)-s.gap;
  const double base=s.gap+(s.trail_down?0:s.trail);
  const bool captions=s.height>=80;
  const double footer=captions?(s.counts?24.:16.):0.;
  const double diameter=std::min(span,double(s.height)-footer)-4;
  if(diameter<=0)return;
  const double r=diameter/2,cx=s.gap+span/2,cy=base+(s.height-footer)/2;
  std::array<uint32_t,4> accents{};
  std::array<double,4> strengths{};
  for(size_t i=0;i<4;++i){
    accents[i]=i<s.colors.size()&&s.colors[i]?*s.colors[i]:(taiko_rim(i)?0xffce8532:0xff464ce3);
    const auto& key=m.keys[i];
    const auto strength=press_strength(key,m.now,s.release_ms);
    const auto motion=scale_animation(animation_state(key,m.now,s.animation_ms,s.animation),s.animation_strength/100.);
    strengths[i]=std::max(strength,motion.flash_alpha);
  }
  paint_split_taiko(c,cx,cy,r,accents,strengths);
  if(captions){
    for(size_t i=0;i<4;++i){
      const double x=s.gap+i*(s.width+s.gap);
      const auto& key=m.keys[i];
      const uint32_t ink=o.theme.ink;
      text(c,s.bindings[i].label,x,base+s.height-footer,int(s.width),std::min(12,s.key_font_size?s.key_font_size:12),ink,true,s.font);
      if(s.counts)text(c,std::to_string(key.count),x,base+s.height-12,int(s.width),10,ink,false,s.font);
    }
  }
}
bool paint_pixels(RenderState& o,cairo_surface_t* surface,CompanionDeckCache* cache=nullptr){
  if(!surface||cairo_surface_status(surface)!=CAIRO_STATUS_SUCCESS)return false;
  std::unique_ptr<cairo_t,decltype(&cairo_destroy)> ctx(cairo_create(surface),cairo_destroy);
  auto* c=ctx.get();auto& s=o.cfg;
  o.theme=resolve_theme(o,o.paint_time);
  cairo_set_operator(c,CAIRO_OPERATOR_SOURCE);rgba(c,s.bg);cairo_paint(c);
  cairo_set_operator(c,CAIRO_OPERATOR_OVER);
  if(!o.hud_message.empty()){
    text(c,o.hud_message,4,std::max(0,o.h/2-9),std::max(1,o.w-8),13,o.theme.ink,false,s.font);
    const bool ok=cairo_status(c)==CAIRO_STATUS_SUCCESS;ctx.reset();cairo_surface_flush(surface);return ok;
  }
  if(!o.hud_extra.empty()){
    paint_extra_hud(c,o);const bool ok=cairo_status(c)==CAIRO_STATUS_SUCCESS;
    ctx.reset();cairo_surface_flush(surface);return ok&&cairo_surface_status(surface)==CAIRO_STATUS_SUCCESS;
  }
  if(o.companion){companion_paint(c,o,cache);const bool ok=cairo_status(c)==CAIRO_STATUS_SUCCESS;ctx.reset();cairo_surface_flush(surface);return ok;}
  const bool drum=taiko_drum_layout(o);
  if(s.show_keys)for(size_t i=0;i<s.bindings.size();++i){
    const auto slot=s.layout.slots[i];
    const double x=s.gap+slot.x*(s.width+s.gap);
    const double y=s.gap+slot.y*(s.height+s.trail+s.gap);
    const double w=slot.span*(s.width+s.gap)-s.gap;
    const double base=y+(s.trail_down?0:s.trail);
    const double trail_y=y+(s.trail_down?s.height:0);
    const auto accent=i<s.colors.size() && s.colors[i]?*s.colors[i]:o.theme.active;
    auto& k=o.model_view().keys[i];
    const auto motion=scale_animation(animation_state(k,o.model_view().now,s.animation_ms,s.animation),s.animation_strength/100.);
    if(s.trail>0&&motion.lane_alpha>0){
      cairo_save(c);cairo_rectangle(c,x,trail_y,w,s.trail);cairo_clip(c);
      const double edge=s.trail_down?trail_y:base;
      auto* glow=cairo_pattern_create_linear(0,edge,0,edge+(s.trail_down?s.trail:-s.trail));
      const double r=(accent&255)/255.,g=((accent>>8)&255)/255.,b=((accent>>16)&255)/255.;
      const double alpha=((accent>>24)&255)/255.*motion.lane_alpha;
      cairo_pattern_add_color_stop_rgba(glow,0,r,g,b,alpha);
      cairo_pattern_add_color_stop_rgba(glow,1,r,g,b,0);
      cairo_set_source(c,glow);cairo_paint(c);cairo_pattern_destroy(glow);cairo_restore(c);
    }
    if(s.trail>0&&s.trail_fx!="solid"){
      paint_trail_fx(c,s,k,i,o.model_view().now,x,s.trail_down?trail_y:base,w,accent);
    }else if(s.trail>0&&s.trail_strength>0){
      cairo_save(c);cairo_rectangle(c,x,trail_y,w,s.trail);cairo_clip(c);
      for(auto& t:k.trails){
        const auto end=t.end<0?o.model_view().now:t.end;
        const double age_start=(o.model_view().now-t.start)*static_cast<double>(s.trail)/s.duration;
        const double age_end=(o.model_view().now-end)*static_cast<double>(s.trail)/s.duration;
        double top,bottom;
        if(s.trail_down){top=trail_y+age_end;bottom=trail_y+std::max(age_start,age_end+2);}
        else{top=base-std::max(age_start,age_end+2);bottom=base-age_end;}
        const double clipped_top=std::max(trail_y,top);
        const double clipped_bottom=std::min(trail_y+s.trail,bottom);
        if(clipped_bottom<=clipped_top)continue;
        const double opacity=s.trail_fade?std::clamp(1.-static_cast<double>(o.model_view().now-end)/s.duration,.12,1.):.9;
        rgba(c,accent,opacity*s.trail_strength/100.);
        rounded(c,x+5,clipped_top,w-10,clipped_bottom-clipped_top,std::min(5,s.radius));cairo_fill(c);
      }
      cairo_restore(c);
    }
    if(o.trails_only||drum)continue;
    const double strength=press_strength(k,o.model_view().now,s.release_ms);
    const auto color=mix_color(o.theme.idle,accent,strength);
    const auto& art=o.artwork_view()[i];
    auto image=select_svg(art,k.down);
    const bool custom_image=bool(image);
    cairo_save(c);
    cairo_rectangle(c,x,base,w,s.height);cairo_clip(c);
    if(motion.scale!=1.||motion.stretch_x!=1.||motion.stretch_y!=1.||motion.rotation!=0.||motion.offset_y!=0.){
      cairo_translate(c,x+w/2,base+s.height/2+motion.offset_y*s.height);
      cairo_rotate(c,motion.rotation);
      cairo_scale(c,motion.scale*motion.stretch_x,motion.scale*motion.stretch_y);
      cairo_translate(c,-x-w/2,-base-s.height/2);
    }
    const double radius=(s.style=="capsule"||s.style=="taiko-drum")?std::min(w,static_cast<double>(s.height))/2:s.radius;
    if(custom_image && art.spec.replace){
      // The artwork is the complete keycap; preserve its transparent silhouette.
    }else if(s.style=="outline"){
      rgba(c,color,.25+.45*strength);rounded(c,x,base,w,s.height,radius);cairo_fill(c);
      rgba(c,mix_color(o.theme.ink,accent,strength),.6+.4*strength);
      cairo_set_line_width(c,2);rounded(c,x+1,base+1,w-2,s.height-2,std::max(0.,radius-1));cairo_stroke(c);
    }else if(s.style=="soft"){
      auto* gradient=cairo_pattern_create_linear(x,base,x,base+s.height);
      auto stop=[&](double at,uint32_t v){cairo_pattern_add_color_stop_rgba(gradient,at,(v&255)/255.,((v>>8)&255)/255.,((v>>16)&255)/255.,((v>>24)&255)/255.);};
      const uint32_t white=(color&0xff000000)|0xffffff,black=color&0xff000000;
      stop(0,mix_color(color,white,.16));stop(1,mix_color(color,black,.18));
      cairo_set_source(c,gradient);rounded(c,x,base,w,s.height,radius);cairo_fill(c);cairo_pattern_destroy(gradient);
    }else{
      rgba(c,color);rounded(c,x,base,w,s.height,radius);cairo_fill(c);
    }
    if(custom_image){
      std::optional<uint32_t> tint;
      if(art.spec.tint){
        auto desired=mix_color(custom_image && art.spec.replace?s.ink:o.theme.ink,accent,strength);
        tint=art.spec.replace?desired:readable_icon_tint(desired,color);
      }
      if(art.spec.replace)draw_svg(c,image,x,base,w,s.height,tint);
      else{
        double ih=std::max(1.,double(art.height));
        double iy=base+(s.counts||art.spec.label?3:(s.height-ih)/2);
        draw_svg(c,image,x+6,iy,w-12,ih,tint);
      }
    }
    if(motion.flash_alpha>0||motion.lane_alpha>0){
      const double alpha=std::max(motion.flash_alpha,motion.lane_alpha);
      // A modest accent highlight, below text; do not wash out custom SVG replacements.
      if(!(custom_image&&art.spec.replace)){
        rgba(c,mix_color(accent,o.theme.ink,.35),alpha);
        rounded(c,x+2,base+2,w-4,s.height-4,std::max(0.,radius-2));cairo_fill(c);
      }
    }
    if(motion.ring_alpha>0.){
      const double limit=std::min(w,static_cast<double>(s.height));
      if(s.animation=="ripple"){
        const double inset=limit*.38*(1.-motion.ring_progress)+2;
        // A light inner edge keeps the pulse visible even while the key is filled.
        rgba(c,mix_color(accent,o.theme.ink,.65),motion.ring_alpha*.95);
        cairo_set_line_width(c,2.5);
        rounded(c,x+inset,base+inset,w-2*inset,s.height-2*inset,std::max(0.,radius-inset*.5));cairo_stroke(c);
      }else if(s.animation=="edge_pulse"){
        const double inset=2+(1-motion.ring_progress)*limit*.10;
        rgba(c,mix_color(accent,o.theme.ink,.60),motion.ring_alpha);
        cairo_set_line_width(c,2+3*(1-motion.ring_progress));
        rounded(c,x+inset,base+inset,w-2*inset,s.height-2*inset,std::max(0.,radius-inset));cairo_stroke(c);
      }else if(s.animation=="glow"){
        for(int j=0;j<4;++j){
          double inset=2+j*2;
          rgba(c,mix_color(accent,o.theme.ink,.35),motion.ring_alpha*(.5-j*.10));
          cairo_set_line_width(c,3.);
          rounded(c,x+inset,base+inset,w-2*inset,s.height-2*inset,std::max(0.,radius-inset));cairo_stroke(c);
        }
      }
    }
    auto label=(!custom_image||art.spec.label||s.counts)?key_label_theme(o,color,(custom_image&&art.spec.replace)||s.style=="outline"||s.style=="soft"):KeyLabelTheme{o.cfg.ink,{}};
    const int label_size=s.key_font_size?s.key_font_size:std::clamp(s.height/3,12,30);
    if(!custom_image || art.spec.label){
      const bool icon=custom_image && !art.spec.replace;
      const double ly=icon?(s.counts?s.height*.43:s.height*.64):(s.counts?s.height*.12:s.height*.30);
      const int size=icon?std::min(label_size,std::max(9,s.height/5)):label_size;
      text(c,s.bindings[i].label,x+4,base+ly,static_cast<int>(w)-8,size,label.ink,true,s.font,label.backing);
    }
    if(s.counts)text(c,std::to_string(k.count),x+4,base+(custom_image?s.height*.72:s.height*.62),static_cast<int>(w)-8,std::clamp(s.height/5,10,18),label.ink,false,s.font,label.backing);
    cairo_restore(c);
  }
  if(s.show_keys&&drum&&!o.trails_only)paint_taiko_drum(c,o);
  if(s.graph){panel_theme(c,o,0,o.key_area(),o.w,o.graph_area()-s.gap);paint_graph(c,o);}
  if(s.rhythm){panel_theme(c,o,0,o.key_area()+o.graph_area(),o.w,o.rhythm_area()-s.gap);paint_rhythm(c,o);}
  if(s.tosu||s.map_view)panel_theme(c,o,0,o.key_area()+o.graph_area()+o.rhythm_area(),o.w,o.tosu_area()+o.map_area()-s.gap);
  if(s.tosu||s.map_view)artwork_backdrop(c,o,0,o.key_area()+o.graph_area()+o.rhythm_area(),o.w,o.tosu_area()+o.map_area()-s.gap);
  if(s.tosu)paint_tosu(c,o);
  if(s.map_view)paint_map(c,o);
  if(s.tablet){panel_theme(c,o,0,o.key_area()+o.graph_area()+o.rhythm_area()+o.tosu_area()+o.map_area(),o.w,o.tablet_area()-s.gap);paint_tablet(c,o);}
  if(s.artwork_mode!="off")paint_now_playing(c,o);
  if(s.stats){
    panel_theme(c,o,0,o.h-64,o.w,64);
    artwork_backdrop(c,o,0,o.h-64,o.w,64);
    const double y=o.h-61;
    char avg[32];std::snprintf(avg,sizeof avg,"%.1f",o.model_view().average());
    const std::string values[]={std::to_string(o.model_view().kps()),std::to_string(o.model_view().peak),avg,std::to_string(o.model_view().total)};
    const char* labels[]={"KPS","PEAK","AVERAGE","TOTAL"};
    const int cell=o.w/4;
    for(int i=0;i<4;++i){
      text(c,values[i],i*cell+2,y,cell-4,19,o.theme.ink,true,s.font);
      text(c,labels[i],i*cell+2,y+24,cell-4,11,o.theme.ink,false,s.font);
    }
    if(o.keyboard_count() && !o.capture_status.keyboard_ready)text(c,s.input_backend=="evdev"?"Selected event input unavailable":"Keyboard/mouse input unavailable",4,y+43,o.w-8,12,o.theme.ink,false,s.font);
    else if(o.pad_count() && !o.capture_status.pad_ready)text(c,s.pad_path.empty()?"Controller js"+std::to_string(s.pad_index)+" unavailable":"Selected controller unavailable",4,y+43,o.w-8,12,o.theme.ink,false,s.font);
    else if(s.layout.invalid)text(c,"Invalid positions; using automatic grid",4,y+43,o.w-8,12,o.theme.ink,false,s.font);
    else if(o.capture_status.lost)text(c,"Input backlog lost edges — held state recovered",4,y+43,o.w-8,12,o.theme.ink,false,s.font);
    else if(o.capture_status.keyboard_valid+o.capture_status.pad_valid!=s.bindings.size())text(c,"Check input bindings in Properties",4,y+43,o.w-8,12,o.theme.ink,false,s.font);
  }
  const bool ok=cairo_status(c)==CAIRO_STATUS_SUCCESS;
  ctx.reset();cairo_surface_flush(surface);
  return ok&&cairo_surface_status(surface)==CAIRO_STATUS_SUCCESS;
}
bool paint(Overlay& o){
  if(!o.surface || cairo_image_surface_get_width(o.surface)!=o.w || cairo_image_surface_get_height(o.surface)!=o.h){
    if(o.surface){if(o.profile)o.profile->account(o.surface);cairo_surface_destroy(o.surface);}
    o.surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,o.w,o.h);
    if(o.cache_text)enable_text_cache(o.surface);
  }
  o.paint_time=clock_ms();
  return paint_pixels(o,o.surface,o.deck_cache.get());
}
RasterFrame OverlayRasterPainter::operator()(RenderState& job,std::vector<uint8_t> pixels){
  RasterFrame result;result.pixels=std::move(pixels);
  result.width=job.w;result.height=job.h;result.model_time=job.model.now;
  result.serial=job.serial;result.submitted_at=job.submitted_at;
  result.drawn_average=static_cast<int64_t>(job.model.average()*10+.5);
  const auto started=std::chrono::steady_clock::now();
  auto surface=raster.create(result.pixels,job.w,job.h,result.stride,job.cache_text);
  if(!surface||!paint_pixels(job,surface.get())){result.failed=true;return result;}
  surface.reset();
  result.paint_us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-started).count();
  return result;
}
void defaults(obs_data_t* d){
  obs_data_set_default_string(d,"keys","z:Z,x:X,Mouse1:M1,Mouse2:M2");
  obs_data_set_default_bool(d,"preset_layout_only",false);
  obs_data_set_default_string(d,"preset","custom");obs_data_set_default_string(d,"companion_deck","keys");
  obs_data_set_default_int(d,"columns",4);obs_data_set_default_int(d,"key_width",84);
  obs_data_set_default_int(d,"key_height",74);obs_data_set_default_int(d,"trail_height",135);
  obs_data_set_default_int(d,"trail_ms",750);obs_data_set_default_int(d,"gap",8);
  obs_data_set_default_int(d,"radius",10);
  obs_data_set_default_int(d,"idle",0xdb272329);obs_data_set_default_int(d,"active",0xffc98b8b);
  obs_data_set_default_int(d,"ink",0xfff6f4f4);obs_data_set_default_int(d,"background",0);
  obs_data_set_default_bool(d,"stats",true);obs_data_set_default_bool(d,"counts",true);
  obs_data_set_default_bool(d,"show_keys",true);
  obs_data_set_default_bool(d,"publish_only",false);
  obs_data_set_default_bool(d,"mouse_aim_capture",false);
  obs_data_set_default_bool(d,"reaction_feed",false);
  obs_data_set_default_bool(d,"graph",false);obs_data_set_default_int(d,"graph_height",74);
  obs_data_set_default_int(d,"graph_seconds",10);obs_data_set_default_int(d,"graph_color",0xffc98b8b);
  obs_data_set_default_string(d,"positions","");obs_data_set_default_string(d,"key_colors","");
  obs_data_set_default_string(d,"style","solid");obs_data_set_default_string(d,"appearance","custom");
  obs_data_set_default_string(d,"font","Sans");obs_data_set_default_int(d,"key_font_size",0);
  obs_data_set_default_string(d,"trail_direction","up");obs_data_set_default_bool(d,"trail_fade",false);
  obs_data_set_default_string(d,"trail_fx","solid");obs_data_set_default_int(d,"trail_density",5);
  obs_data_set_default_int(d,"trail_strength",100);obs_data_set_default_int(d,"animation_strength",100);
  obs_data_set_default_int(d,"release_ms",0);
  obs_data_set_default_string(d,"animation","none");obs_data_set_default_int(d,"animation_ms",240);
  obs_data_set_default_string(d,"input_backend","auto");obs_data_set_default_string(d,"keyboard_path","");obs_data_set_default_string(d,"mouse_path","");
  obs_data_set_default_string(d,"encoder_path","");
  obs_data_set_default_int(d,"encoder_left",-1);obs_data_set_default_int(d,"encoder_right",-1);
  obs_data_set_default_int(d,"encoder_counts_left",120);obs_data_set_default_int(d,"encoder_counts_right",120);
  obs_data_set_default_string(d,"pad_path","");obs_data_set_default_int(d,"pad_index",0);obs_data_set_default_int(d,"pad_threshold",60);
  obs_data_set_default_bool(d,"rhythm",false);obs_data_set_default_bool(d,"rhythm_holds",false);
  obs_data_set_default_bool(d,"tablet",false);obs_data_set_default_string(d,"tablet_path","");obs_data_set_default_int(d,"tablet_height",110);
  obs_data_set_default_bool(d,"tosu",false);obs_data_set_default_int(d,"tosu_port",24050);
  obs_data_set_default_bool(d,"map_view",false);
  obs_data_set_default_string(d,"beatmap_artwork_mode","off");
  obs_data_set_default_bool(d,"beatmap_artwork_full_theme",false);
  obs_data_set_default_bool(d,"beatmap_artwork_palette",false);obs_data_set_default_bool(d,"beatmap_artwork_backdrop",false);
  obs_data_set_default_int(d,"beatmap_artwork_height",112);obs_data_set_default_int(d,"beatmap_artwork_strength",70);
  obs_data_set_default_string(d,"telemetry_provider","tosu");obs_data_set_default_int(d,"sc_port",20727);
  obs_data_set_default_bool(d,"practice_attempts",false);
  obs_data_set_default_bool(d,"chart_clock",false);
  obs_data_set_default_int(d,"chart_age_ms",250);
  obs_data_set_default_string(d,"analytics_preset","standard");
  obs_data_set_default_int(d,"analytics_window",12);obs_data_set_default_int(d,"analytics_chord",20);
  obs_data_set_default_int(d,"analytics_burst",250);obs_data_set_default_int(d,"analytics_cadence",1000);
  obs_data_set_default_int(d,"analytics_stream_gap",250);obs_data_set_default_int(d,"analytics_stream_min",3);
  obs_data_set_default_int(d,"rhythm_seconds",4);obs_data_set_default_int(d,"rhythm_row",14);
  obs_data_set_default_int(d,"reference_bpm",0);obs_data_set_default_int(d,"subdivision",2);
}
Settings read_settings(obs_data_t* d,bool companion){
  auto integer=[&](const char* k,int lo,int hi){return static_cast<int>(std::clamp(obs_data_get_int(d,k),static_cast<long long>(lo),static_cast<long long>(hi)));};
  Settings n;
  if(companion){
    n.companion_link=obs_data_get_string(d,"companion_link");
    if(n.companion_link.size()>80)n.companion_link="invalid";
    const std::string hand=obs_data_get_string(d,"companion_aim_hand");
    n.companion_aim.hand=hand=="left"?AimHand::Left:hand=="right"?AimHand::Right:AimHand::Off;
    n.companion_aim.x0=integer("aim_x0",0,99);n.companion_aim.x1=integer("aim_x1",1,100);
    n.companion_aim.y0=integer("aim_y0",0,99);n.companion_aim.y1=integer("aim_y1",1,100);
    n.companion_aim.rotation=integer("aim_rotation",0,270);
    n.companion_aim.device=std::string(obs_data_get_string(d,"companion_aim_device"))=="mouse"?AimDevice::Mouse:AimDevice::Tablet;
    n.companion_appearance=controller_appearance(obs_data_get_string(d,"companion_appearance"));
    n.companion_finish=controller_finish(obs_data_get_string(d,"companion_finish"));
    n.companion_fingers=obs_data_get_bool(d,"companion_fingers");
    n.companion_analog=obs_data_get_bool(d,"companion_analog");
    n.companion_relative=obs_data_get_bool(d,"companion_relative");
    n.companion_reactions=obs_data_get_bool(d,"companion_reactions");
    n.reaction_policy.combo_step=integer("reaction_combo_step",25,1000);
    n.reaction_policy.duration_percent=integer("reaction_duration",50,200);
    n.reaction_policy.milestone=obs_data_get_bool(d,"reaction_milestone");
    n.reaction_policy.miss=obs_data_get_bool(d,"reaction_miss");
    n.reaction_policy.slider_break=obs_data_get_bool(d,"reaction_slider");
    n.reaction_policy.rest=obs_data_get_bool(d,"reaction_rest");
    n.reaction_policy.results=obs_data_get_bool(d,"reaction_results");
    n.companion_expression=integer("companion_expression",0,100);
    n.companion_finger_map=parse_finger_map(obs_data_get_string(d,"companion_finger_map"));
    n.companion_scale=integer("companion_scale",50,200);
    n.companion_coat=static_cast<uint32_t>(obs_data_get_int(d,"companion_coat"));
    n.companion_eyes=static_cast<uint32_t>(obs_data_get_int(d,"companion_eyes"));
    n.companion_labels=obs_data_get_bool(d,"companion_labels");
    n.companion_sleep=obs_data_get_bool(d,"companion_sleep");
    n.character_preset=obs_data_get_string(d,"character_preset");
    n.character_seed=obs_data_get_string(d,"character_seed");if(n.character_seed.size()>128)n.character_seed.resize(128);
    n.character_marking=obs_data_get_string(d,"character_marking");
    n.character_accessory=obs_data_get_string(d,"character_accessory");
    n.character_override=obs_data_get_bool(d,"character_override");
    n.character=make_character(n.character_preset,n.character_seed,n.character_override,n.companion_coat,n.companion_eyes,n.character_marking,n.character_accessory);
    if(n.character_preset=="workshop"){
      const auto* raw=obs_data_get_string(d,"character_recipe");
      if(std::strlen(raw)<=16384){
        if(auto recipe=decode_recipe(QByteArray(raw)))n.character=recipe->character;
      }
    }
  }
  n.companion_deck=obs_data_get_string(d,"companion_deck");
  if(n.companion_deck!="drums"&&n.companion_deck!="arcade"&&n.companion_deck!="guitar")n.companion_deck="keys";
  n.bindings=parse_bindings(obs_data_get_string(d,"keys"));
  n.art_specs=read_svg_settings(d,n.bindings);
  n.cols=integer("columns",1,16);
  n.cols=std::max(n.cols,(static_cast<int>(n.bindings.size())+3)/4);
  n.width=integer("key_width",40,160);n.height=integer("key_height",40,140);
  n.trail=integer("trail_height",0,220);n.duration=integer("trail_ms",100,3000);
  n.gap=integer("gap",0,24);n.radius=integer("radius",0,32);
  n.idle=static_cast<uint32_t>(obs_data_get_int(d,"idle"));n.active=static_cast<uint32_t>(obs_data_get_int(d,"active"));
  n.ink=static_cast<uint32_t>(obs_data_get_int(d,"ink"));n.bg=static_cast<uint32_t>(obs_data_get_int(d,"background"));
  n.stats=obs_data_get_bool(d,"stats");n.counts=obs_data_get_bool(d,"counts");
  n.show_keys=obs_data_get_bool(d,"show_keys");n.publish_only=!companion&&obs_data_get_bool(d,"publish_only");
  n.positions=obs_data_get_string(d,"positions");n.layout=make_layout(n.bindings.size(),n.cols,n.positions);
  n.colors=parse_colors(obs_data_get_string(d,"key_colors"));
  n.style=obs_data_get_string(d,"style");n.font=trim(obs_data_get_string(d,"font"));
  if(n.font.empty())n.font="Sans";
  if(n.font.size()>128)n.font="Sans";
  n.key_font_size=integer("key_font_size",0,64);
  n.trail_down=std::string(obs_data_get_string(d,"trail_direction"))=="down";
  n.trail_fx=obs_data_get_string(d,"trail_fx");if(!valid_trail_fx(n.trail_fx))n.trail_fx="solid";
  n.trail_strength=integer("trail_strength",0,100);n.trail_density=integer("trail_density",1,8);
  n.animation_strength=integer("animation_strength",0,100);
  n.trail_fade=obs_data_get_bool(d,"trail_fade");n.release_ms=integer("release_ms",0,500);
  n.animation=obs_data_get_string(d,"animation");n.animation_ms=integer("animation_ms",80,650);
  n.graph=obs_data_get_bool(d,"graph");n.graph_height=integer("graph_height",24,180);
  n.graph_seconds=integer("graph_seconds",2,30);n.graph_color=static_cast<uint32_t>(obs_data_get_int(d,"graph_color"));
  n.input_backend=obs_data_get_string(d,"input_backend");n.keyboard_path=obs_data_get_string(d,"keyboard_path");n.mouse_path=obs_data_get_string(d,"mouse_path");
  n.encoder_path=obs_data_get_string(d,"encoder_path");
  n.encoder_codes={integer("encoder_left",-1,REL_MAX),integer("encoder_right",-1,REL_MAX)};
  for(auto& code:n.encoder_codes)if(!relative_code(code))code=-1;
  n.encoder_counts={integer("encoder_counts_left",1,65536),integer("encoder_counts_right",1,65536)};
  n.pad_path=obs_data_get_string(d,"pad_path");n.pad_index=integer("pad_index",0,15);n.pad_threshold=integer("pad_threshold",20,95);
  n.mouse_aim_capture=obs_data_get_bool(d,"mouse_aim_capture");
  n.reaction_feed=obs_data_get_bool(d,"reaction_feed");
  n.practice_attempts=!companion&&obs_data_get_bool(d,"practice_attempts");
  n.chart_clock=!companion&&obs_data_get_bool(d,"chart_clock");
  n.chart_age_ms=integer("chart_age_ms",0,1000);
  n.tablet=obs_data_get_bool(d,"tablet");n.tablet_path=obs_data_get_string(d,"tablet_path");n.tablet_height=integer("tablet_height",60,220);
  n.map_view=obs_data_get_bool(d,"map_view");
  n.artwork_mode=obs_data_get_string(d,"beatmap_artwork_mode");
  if(n.artwork_mode!="card"&&n.artwork_mode!="image")n.artwork_mode="off";
  n.artwork_full_theme=obs_data_get_bool(d,"beatmap_artwork_full_theme");
  n.artwork_palette=obs_data_get_bool(d,"beatmap_artwork_palette");
  n.artwork_backdrop=obs_data_get_bool(d,"beatmap_artwork_backdrop");
  n.artwork_height=integer("beatmap_artwork_height",80,360);
  n.artwork_strength=integer("beatmap_artwork_strength",0,100);
  n.tosu=obs_data_get_bool(d,"tosu");n.tosu_port=integer("tosu_port",1,65535);
  n.sc_port=integer("sc_port",1,65535);
  n.telemetry_provider=jkps::telemetry_provider(obs_data_get_string(d,"telemetry_provider"));
  n.rhythm=obs_data_get_bool(d,"rhythm");n.rhythm_holds=obs_data_get_bool(d,"rhythm_holds");n.rhythm_seconds=integer("rhythm_seconds",2,12);
  n.rhythm_row=integer("rhythm_row",10,24);
  n.analytics_policy=analytics_preset(obs_data_get_string(d,"analytics_preset"),{
    integer("analytics_window",2,12)*1000,integer("analytics_chord",1,80),integer("analytics_burst",50,1000),
    integer("analytics_cadence",100,2000),integer("analytics_stream_gap",50,1000),integer("analytics_stream_min",3,16)});
  n.reference_bpm=integer("reference_bpm",0,400);if(n.reference_bpm>0)n.reference_bpm=std::max(30,n.reference_bpm);
  n.subdivision=integer("subdivision",1,8);
  return n;
}
void update(void* data,obs_data_t* d){
  auto& o=*static_cast<Overlay*>(data);std::lock_guard lock(o.mutex);
  auto n=read_settings(d,o.companion);
  if(o.companion){
    // Companion is a separate character surface, not a duplicate stats panel.
    n.stats=n.graph=n.rhythm=n.tosu=n.map_view=false;
    const bool independent_aim=n.companion_aim.hand!=AimHand::Off&&n.companion_link.empty();
    n.tablet=independent_aim&&n.companion_aim.device==AimDevice::Tablet;
    n.mouse_aim_capture=independent_aim&&n.companion_aim.device==AimDevice::Mouse;
    n.reaction_feed=n.companion_reactions&&n.companion_link.empty();
    n.artwork_mode="off";n.artwork_backdrop=false;
    if(!n.companion_link.empty()){n.artwork_palette=n.artwork_full_theme=false;}
    if(n.companion_link!=o.cfg.companion_link){
      o.linked_feed.reset();o.linked_state={};o.linked_live=false;
      o.model=Model(n.bindings.size());o.companion_since=clock_ms();
    }
  }
  bool bindings_changed=n.bindings.size()!=o.cfg.bindings.size();
  if(!bindings_changed)for(size_t i=0;i<n.bindings.size();++i)
    if(lower(n.bindings[i].name)!=lower(o.cfg.bindings[i].name)){bindings_changed=true;break;}
  if(!n.needs_art()||n.telemetry_port()!=o.cfg.telemetry_port()||n.telemetry_provider!=o.cfg.telemetry_provider)o.clear_beatmap_art();
  if(n.needs_map_timing()!=o.cfg.needs_map_timing() || n.needs_telemetry()!=o.cfg.needs_telemetry() || n.telemetry_port()!=o.cfg.telemetry_port() || n.telemetry_provider!=o.cfg.telemetry_provider){
    o.telemetry.reset();o.telemetry_health={};o.health_sample_at=-1;o.tosu_poller.configure(n.needs_telemetry() && o.visible,n.telemetry_port(),n.telemetry_provider,n.needs_map_timing());
  }
  if(n.reaction_policy!=o.cfg.reaction_policy||n.companion_reactions!=o.cfg.companion_reactions||n.companion_link!=o.cfg.companion_link||
     n.telemetry_port()!=o.cfg.telemetry_port()||n.telemetry_provider!=o.cfg.telemetry_provider){
    o.reactions.reset();o.game_reaction={};
  }
  if(n.practice_attempts!=o.cfg.practice_attempts||n.telemetry_port()!=o.cfg.telemetry_port()||n.telemetry_provider!=o.cfg.telemetry_provider){
    o.practice.observe({},clock_ms());o.practice_seen.reset();o.practice_view=o.practice.view();
  }
  if(n.chart_clock!=o.cfg.chart_clock||n.chart_age_ms!=o.cfg.chart_age_ms||
     n.telemetry_provider!=o.cfg.telemetry_provider||n.telemetry_port()!=o.cfg.telemetry_port()||bindings_changed){
    o.clock_bridge.reset();o.chart_view.reset();
  }
  if(n.analytics_policy!=o.cfg.analytics_policy||n.subdivision!=o.cfg.subdivision)o.chart_view.reset();
  o.cfg=std::move(n);o.invalidate_hud_feed();
  if(bindings_changed){
    o.model=Model(o.cfg.bindings.size());o.practice.reset();o.practice_seen.reset();o.practice_view={};
    if(o.feed&&o.feed_published){std::lock_guard lock(o.feed->mutex);o.feed->live=false;o.feed->state={};o.feed_published=false;}
  }
  o.configure_capture();
  o.dimensions();if(o.companion)o.retire_raster();else o.prepare_art();
}
// The projected state is a presentation-only copy. It cannot start capture,
// request telemetry, or mutate the parent model.
constexpr const char* hud_panels[]={"stats","graph","rhythm","holds","keys","trails","input","game","map","tablet","artwork","image","judgments","metadata","timing-summary","connection","lane-balance","chords","bursts","lane-holds","lane-cadence","streams","consistency","activity-map","rate-comparison","peak-history","practice","encoder-motion","chart-timing"};
constexpr const char* hud_labels[]={"KPS / statistics","KPS history","Tap timing","Hold duration","Keys only","Trails only","Keys and trails","Game telemetry","Beatmap timing / difficulty","Tablet","Now playing card","Artwork only","Judgment counters / score","Beatmap metadata","Recent timing summary","Provider connection health","Input balance","Chord activity","Input bursts","Lane hold statistics","Lane cadence","Stream activity","Rhythm consistency","Input activity map","Rolling / sensitive KPS","Five-minute peak KPS history","Practice statistics","Relative encoder motion","Chart clock / calibrated input estimate"};
static_assert(std::size(hud_panels)==std::size(hud_labels));
void configure_hud_projection(RenderState& state,std::string_view panel,int width){
  auto& c=state.cfg;
  const bool map_enabled=c.map_view,tablet_enabled=c.tablet,telemetry_enabled=c.needs_telemetry(),art_enabled=c.needs_art();
  c.publish_only=false;
  c.show_keys=c.stats=c.graph=c.rhythm=c.tosu=c.map_view=c.tablet=false;c.artwork_mode="off";
  state.trails_only=false;state.hud_message.clear();state.hud_extra.clear();
  if(panel=="keys"||panel=="trails"||panel=="input"){
    c.show_keys=true;
    if(panel=="keys")c.trail=0;
    if(panel=="trails"){c.height=0;state.trails_only=true;}
    if(c.bindings.empty()){
      c.show_keys=false;state.hud_message="No inputs configured";
    }else if(panel=="trails"&&(!c.trail||c.trail_fx=="off"||!c.trail_strength)){
      c.show_keys=false;state.hud_message="Enable trails on the linked overlay";
    }
  }else if(panel=="stats")c.stats=true;
  else if(panel=="graph")c.graph=true;
  else if(panel=="rhythm"||panel=="holds"){c.rhythm=true;c.rhythm_holds=panel=="holds";}
  else if(panel=="game"){c.tosu=true;if(!telemetry_enabled)state.hud_message="Enable telemetry on the linked overlay";}
  else if(input_analytics_panel(panel)||panel=="peak-history"||panel=="practice"){
    state.hud_extra=std::string(panel);
    if(c.bindings.empty())state.hud_message="No inputs configured";
  }
  else if(panel=="encoder-motion"||panel=="chart-timing"){
    state.hud_extra=std::string(panel);
  }
  else if(panel=="judgments"||panel=="metadata"||panel=="timing-summary"||panel=="connection"){
    state.hud_extra=std::string(panel);
    if(!telemetry_enabled)state.hud_message="Enable telemetry on the linked overlay";
  }
  else if(panel=="map"){c.map_view=true;if(!map_enabled)state.hud_message="Enable beatmap timing on the linked overlay";}
  else if(panel=="tablet"){c.tablet=true;if(!tablet_enabled)state.hud_message="Enable tablet input on the linked overlay";}
  else if(panel=="artwork"||panel=="image"){
    c.artwork_mode=panel=="image"?"image":"card";
    if(!art_enabled)state.hud_message="Enable artwork on the linked overlay";
  }
  state.w=c.show_keys?c.layout.cols*(c.width+c.gap)+c.gap:width;
  state.h=std::max(1,state.key_area()+state.graph_area()+state.rhythm_area()+state.tosu_area()+state.map_area()+state.tablet_area()+state.artwork_area()+(c.stats?64:0));
  if(!state.hud_extra.empty()){
    state.h=panel=="judgments"?104:96;
    if(panel=="lane-balance")state.h=50+24*int(c.bindings.size());
    else if(panel=="lane-holds")state.h=50+46*int(c.bindings.size());
    else if(panel=="lane-cadence")state.h=50+34*int(c.bindings.size());
    else if(panel=="chords"||panel=="bursts"||panel=="streams")state.h=112;
    else if(panel=="consistency")state.h=154;
    else if(panel=="activity-map")state.h=48+46*c.layout.rows;
    else if(panel=="rate-comparison")state.h=92+32*int(c.bindings.size());
    else if(panel=="peak-history")state.h=156;
    else if(panel=="practice")state.h=254;
    else if(panel=="encoder-motion"||panel=="chart-timing")state.h=180;
  }
  if(!state.hud_message.empty()&&state.h<32)state.h=64;
}
RenderState hud_projection(RenderState state,std::string_view panel,int width){
  configure_hud_projection(state,panel,width);return state;
}
void project_hud(Overlay& o,std::shared_ptr<const RenderState> snapshot,bool retain_geometry=false){
  if(snapshot){
    // Reuse the existing presentation storage; all panels retain the same
    // model/artwork publication, never a pointer into the live source.
    o.cfg=snapshot->cfg;
    o.capture_status=snapshot->capture_status;
    o.art_started=snapshot->art_started;
    o.beatmap_art=snapshot->beatmap_art;
    o.telemetry=snapshot->telemetry;
    o.telemetry_health=snapshot->telemetry_health;
    o.chart_view=snapshot->chart_view;
    o.hud_parent=snapshot;
    configure_hud_projection(o,o.hud_panel,o.hud_width);
    if(o.profile){
      ++o.profile->hud_shared_views;
      if(input_analytics_panel(o.hud_panel)&&snapshot->input_summary)++o.profile->analytics_views;
    }
  }else{
    const auto w=o.w,h=o.h;const auto cached=o.cache_text;
    static_cast<RenderState&>(o)=RenderState{};
    o.cache_text=cached;
    o.w=retain_geometry?w:o.hud_width;o.h=retain_geometry?h:64;
    o.hud_message="Linked overlay unavailable";
  }
  o.hud_seen=std::move(snapshot);o.dirty=true;o.urgent=true;
}
void hud_defaults(obs_data_t* d){
  obs_data_set_default_string(d,"hud_link","");
  obs_data_set_default_string(d,"hud_panel","stats");
  obs_data_set_default_int(d,"hud_width",340);
}
void hud_update(void* data,obs_data_t* d){
  auto& o=*static_cast<Overlay*>(data);std::lock_guard lock(o.mutex);
  std::string link=obs_data_get_string(d,"hud_link");
  if(link.size()>80)link="invalid";
  if(link!=o.hud_link){o.set_hud_feed({});o.hud_link=std::move(link);}
  o.hud_panel=obs_data_get_string(d,"hud_panel");
  if(std::none_of(std::begin(hud_panels),std::end(hud_panels),[&](auto* p){return o.hud_panel==p;}))o.hud_panel="stats";
  o.set_hud_feed(o.linked_feed);
  o.hud_width=int(std::clamp<int64_t>(obs_data_get_int(d,"hud_width"),240,1600));
  project_hud(o,o.hud_seen);o.retire_raster();
}
void* create_hud(obs_data_t* d,obs_source_t* source){
  auto* o=new Overlay(source,false,true);hud_update(o,d);return o;
}
void hud_tick(Overlay& o){
  if(!obs_source_showing(o.source)){
    if(o.visible){o.set_hud_feed({});o.visible=false;project_hud(o,{},true);o.retire_raster();}
    return;
  }
  o.visible=true;
  o.set_hud_feed(lookup_feed(o.hud_link));
  std::shared_ptr<const RenderState> snapshot;
  if(o.linked_feed){
    std::lock_guard lock(o.linked_feed->mutex);
    if(o.linked_feed->live)snapshot=o.linked_feed->hud_snapshot;
  }
  if(snapshot!=o.hud_seen || (!snapshot&&o.hud_message!="Linked overlay unavailable")){
    const bool retired=bool(snapshot)!=bool(o.hud_seen);
    project_hud(o,snapshot,true);
    if(retired)o.retire_raster();
  }
}
void reset_hotkey(void* data,obs_hotkey_id,obs_hotkey_t*,bool pressed){if(pressed)static_cast<Overlay*>(data)->reset();}
void* create(obs_data_t* d,obs_source_t* source){
  auto* o=new Overlay(source);update(o,d);
  o->reset_hotkey=obs_hotkey_register_source(source,"jkps.reset","Reset Beatprint statistics",reset_hotkey,o);
  return o;
}
void* create_companion(obs_data_t* d,obs_source_t* source){
  auto* o=new Overlay(source,true);update(o,d);return o;
}
void companion_defaults(obs_data_t* d){
  defaults(d);obs_data_set_default_string(d,"companion_deck","keys");
  obs_data_set_default_string(d,"companion_link","");
  obs_data_set_default_string(d,"companion_aim_hand","off");
  obs_data_set_default_string(d,"companion_aim_device","tablet");
  obs_data_set_default_string(d,"companion_appearance","auto");
  obs_data_set_default_string(d,"companion_finish","classic");
  obs_data_set_default_bool(d,"companion_fingers",false);
  obs_data_set_default_bool(d,"companion_analog",false);
  obs_data_set_default_bool(d,"companion_relative",false);
  obs_data_set_default_bool(d,"companion_reactions",false);
  obs_data_set_default_int(d,"reaction_combo_step",100);
  obs_data_set_default_int(d,"reaction_duration",100);
  for(auto* key:{"reaction_milestone","reaction_miss","reaction_slider","reaction_rest","reaction_results"})obs_data_set_default_bool(d,key,true);
  obs_data_set_default_int(d,"companion_expression",0);
  obs_data_set_default_string(d,"companion_finger_map","");
  obs_data_set_default_int(d,"aim_x0",0);obs_data_set_default_int(d,"aim_x1",100);
  obs_data_set_default_int(d,"aim_y0",0);obs_data_set_default_int(d,"aim_y1",100);
  obs_data_set_default_int(d,"aim_rotation",0);
  obs_data_set_default_int(d,"companion_scale",100);
  obs_data_set_default_int(d,"companion_coat",0xff39323a);
  obs_data_set_default_int(d,"companion_eyes",0xffa9e7b5);
  obs_data_set_default_bool(d,"companion_labels",true);obs_data_set_default_bool(d,"companion_sleep",true);
  obs_data_set_default_string(d,"character_preset","classic");
  obs_data_set_default_string(d,"character_recipe","");
  obs_data_set_default_string(d,"character_seed","1");
  obs_data_set_default_string(d,"character_marking","auto");
  obs_data_set_default_string(d,"character_accessory","auto");
  obs_data_set_default_bool(d,"character_override",false);
}
void destroy(void* data){delete static_cast<Overlay*>(data);}
bool reset_button(obs_properties_t*,obs_property_t*,void* data){if(data)static_cast<Overlay*>(data)->reset();return false;}
bool reload_art_button(obs_properties_t*,obs_property_t*,void* data){
  if(data){auto& o=*static_cast<Overlay*>(data);std::lock_guard lock(o.mutex);o.prepare_art(true);}
  return false;
}
bool import_skin_button(obs_properties_t*,obs_property_t*,void* data){
  if(!data)return false;
  auto* path=obs_module_config_path("skin-assets");
  bool result=jkps::skin_dialog(static_cast<Overlay*>(data)->source,true,path);
  bfree(path);return result;
}
bool export_skin_button(obs_properties_t*,obs_property_t*,void* data){
  return data && jkps::skin_dialog(static_cast<Overlay*>(data)->source,false,nullptr);
}
bool layout_button(obs_properties_t*,obs_property_t*,void* data){
  return data && jkps::edit_source_layout(static_cast<Overlay*>(data)->source);
}
bool contextual_properties(obs_properties_t*,obs_property_t*,obs_data_t*);
void keyboard_properties(obs_properties_t* p){
  auto* mode=obs_properties_add_list(p,"input_backend","Keyboard / mouse capture",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(mode,"Automatic (X11 only)","auto");
  obs_property_list_add_string(mode,"Linux event devices (explicit opt-in)","evdev");
  obs_property_list_add_string(mode,"Disabled","off");
  obs_property_set_modified_callback(mode,contextual_properties);
  obs_property_set_long_description(mode,"Event-device mode reads configured inputs from explicitly selected devices while the source is visible, including outside the game. No permissions are changed. On native Wayland, automatic mode leaves keyboard/mouse capture off.");
  auto* keyboard=obs_properties_add_text(p,"keyboard_path","Keyboard event device path",OBS_TEXT_DEFAULT);
  auto* mouse=obs_properties_add_text(p,"mouse_path","Mouse event device path",OBS_TEXT_DEFAULT);
  obs_property_set_long_description(keyboard,"Enter a selected /dev/input/eventN or persistent /dev/input/by-id/...-event-kbd link. Physical US key names or KEY_* codes. Blank disables keyboard.");
  obs_property_set_long_description(mouse,"Enter a selected /dev/input/eventN or persistent /dev/input/by-id/...-event-mouse link. Blank disables mouse.");
}
void encoder_properties(obs_properties_t* p){
  auto* device=obs_properties_add_text(p,"encoder_path","Relative encoder event device",OBS_TEXT_DEFAULT);
  obs_property_set_long_description(device,"Explicit opt-in: /dev/input/eventN or a persistent by-id/by-path link. Only selected EV_REL channels are retained while visible; no grabs or permission changes. Blank disables capture.");
  for(auto [key,label]:{std::pair{"encoder_left","Left encoder channel"},std::pair{"encoder_right","Right encoder channel"}}){
    auto* channel=obs_properties_add_list(p,key,label,OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
    obs_property_list_add_int(channel,"Disabled",-1);
    for(auto [name,code]:{std::pair{"REL_DIAL",REL_DIAL},std::pair{"REL_WHEEL",REL_WHEEL},
        std::pair{"REL_HWHEEL",REL_HWHEEL},std::pair{"REL_WHEEL_HI_RES",REL_WHEEL_HI_RES},
        std::pair{"REL_HWHEEL_HI_RES",REL_HWHEEL_HI_RES},std::pair{"REL_X",REL_X},std::pair{"REL_Y",REL_Y}})
      obs_property_list_add_int(channel,name,code);
    obs_property_set_long_description(channel,"Select only the channel reported by your encoder. Do not select both legacy and high-resolution reports of the same wheel. Duplicate channels use the left side only.");
  }
}
void controller_properties(obs_properties_t* p,void* data){
  auto* device=obs_properties_add_list(p,"pad_path","Controller identity",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(device,"Numbered device (legacy jsN)","");
  obs_property_set_modified_callback(device,contextual_properties);
  for(const auto& path:persistent_controllers())
    obs_property_list_add_string(device,path.substr(11).c_str(),path.c_str());
  if(data){
    auto& o=*static_cast<Overlay*>(data);std::lock_guard lock(o.mutex);
    bool found=o.cfg.pad_path.empty();
    for(size_t i=0;i<obs_property_list_item_count(device);++i)
      if(o.cfg.pad_path==obs_property_list_item_string(device,i))found=true;
    if(!found)obs_property_list_add_string(device,("Unavailable: "+o.cfg.pad_path).c_str(),o.cfg.pad_path.c_str());
  }
  obs_property_set_long_description(device,"Persistent by-id or by-path link. When unavailable, no other controller is selected. By-path follows the physical port; by-id follows the identifier assigned by Linux.");
  obs_properties_add_int(p,"pad_index","Controller device index (jsN)",0,15,1);
}
obs_properties_t* group(obs_properties_t* root,const char* key,const char* label){
  auto* p=obs_properties_create();
  obs_properties_add_group(root,key,label,OBS_GROUP_NORMAL,p);
  return p;
}
bool contextual_properties(obs_properties_t* p,obs_property_t*,obs_data_t* d){
  while(auto* parent=obs_properties_get_parent(p))p=parent;
  bool changed=false;
  auto visible=[&](const char* name,bool value){
    if(auto* prop=obs_properties_get(p,name);prop&&obs_property_visible(prop)!=value){
      obs_property_set_visible(prop,value);changed=true;
    }
  };
  auto flag=[&](const char* key){return obs_data_get_bool(d,key);};
  auto str=[&](const char* key){return std::string(obs_data_get_string(d,key));};
  const bool companion=obs_properties_get(p,"companion_link")!=nullptr;
  const bool independent=!companion||str("companion_link").empty();
  const auto bindings=parse_bindings(str("keys"));
  bool pad=std::any_of(bindings.begin(),bindings.end(),[](const auto& b){return is_pad_name(b.name);});
  std::string warning;
  const auto raw=str("keys");
  size_t tokens=0;
  for(size_t start=0;start<raw.size();){
    auto end=raw.find(',',start);
    auto item=trim(raw.substr(start,end-start));
    if(!item.empty())++tokens;
    if(end==std::string::npos)break;
    start=end+1;
  }
  if(bindings.empty())warning="No inputs configured.";
  else if(tokens>bindings.size())warning="Some inputs were omitted (duplicate or empty names, or more than 32 inputs).";
  if(make_layout(bindings.size(),int(std::clamp<int64_t>(obs_data_get_int(d,"columns"),1,16)),str("positions")).invalid){
    if(!warning.empty())warning+=" ";
    warning+="Invalid or overlapping positions; using automatic layout.";
  }
  if(auto* prop=obs_properties_get(p,"input_warning")){
    if(!warning.empty()&&warning!=obs_property_description(prop)){
      obs_property_set_description(prop,warning.c_str());changed=true;
    }
    visible("input_warning",independent&&!warning.empty());
  }
  const bool keyboard=std::any_of(bindings.begin(),bindings.end(),[](const auto& b){return !is_pad_name(b.name);});
  visible("input_backend",independent&&keyboard);
  visible("keyboard_path",independent&&keyboard&&str("input_backend")=="evdev");
  visible("mouse_path",independent&&keyboard&&str("input_backend")=="evdev");
  visible("pad_path",independent&&pad);visible("pad_index",independent&&pad&&str("pad_path").empty());visible("pad_threshold",independent&&pad);
  if(companion){
    visible("independent_group",independent);
    const bool aiming=str("companion_aim_hand")=="left"||str("companion_aim_hand")=="right";
    const bool mouse=str("companion_aim_device")=="mouse";
    visible("companion_aim_device",aiming);
    visible("companion_finger_map",flag("companion_fingers"));
    visible("visual_fingers",!independent&&flag("companion_fingers"));
    visible("tablet_path",aiming&&independent&&!mouse);
    visible("aim_link_guide",aiming&&!independent&&!mouse);
    visible("mouse_link_guide",aiming&&!independent&&mouse);
    visible("mouse_aim_guide",aiming&&mouse);
    for(auto* key:{"aim_x0","aim_x1","aim_y0","aim_y1","aim_rotation"})visible(key,aiming);
    visible("companion_artwork_group",independent);
    visible("reaction_link_guide",!independent&&flag("companion_reactions"));
    for(auto* key:{"reaction_combo_step","reaction_duration","reaction_milestone","reaction_miss","reaction_slider","reaction_rest","reaction_results"})visible(key,flag("companion_reactions"));
    const bool classic=str("character_preset")=="classic"||str("character_preset").empty();
    for(auto* key:{"character_seed","shuffle_seed","previous_seed","copy_seed"})visible(key,str("character_preset")=="seeded");
    const bool workshop=str("character_preset")=="workshop";
    visible("character_override",!classic&&!workshop);
    visible("companion_coat",!workshop&&(classic||flag("character_override")));
    visible("companion_eyes",!workshop&&(classic||flag("character_override")));
    visible("character_marking",!workshop);visible("character_accessory",!workshop);
    if(obs_properties_get(p,"recipe_warning")){
      const auto raw=str("character_recipe");
      const bool invalid=workshop&&(raw.size()>16384||!decode_recipe(QByteArray::fromStdString(raw)));
      visible("recipe_warning",invalid);
    }
    const bool artwork=independent&&flag("beatmap_artwork_palette");
    const bool telemetry=artwork||(independent&&flag("companion_reactions"));
    visible("beatmap_artwork_strength",artwork);visible("telemetry_provider",telemetry);
    visible("tosu_port",telemetry&&str("telemetry_provider")!="sc"&&str("telemetry_provider")!="appbridge");
    visible("sc_port",telemetry&&str("telemetry_provider")=="sc");
    return changed;
  }
  const bool keys=flag("show_keys");
  const bool height=keys&&obs_data_get_int(d,"trail_height")>0;
  const auto fx=str("trail_fx");
  const bool trail=height&&fx!="off";
  // Lane pulse also uses the reserved trail area even if decorative trails are off.
  visible("trail_fx",height);visible("trail_direction",height);
  visible("trail_ms",trail);visible("trail_fade",trail);visible("trail_strength",trail);
  visible("trail_density",trail&&fx!="solid"&&fx!="smear"&&fx!="ribbon"&&fx!="glow"&&fx!="inertia"&&fx!="note"&&fx!="release_rings");
  visible("animation_ms",keys&&str("animation")!="none");
  visible("animation_strength",keys&&str("animation")!="none");
  visible("graph_height",flag("graph"));visible("graph_seconds",flag("graph"));visible("graph_color",flag("graph"));
  for(auto* name:{"rhythm_holds","rhythm_seconds","rhythm_row"})visible(name,flag("rhythm"));
  visible("reference_bpm",flag("rhythm")&&!flag("rhythm_holds")&&!flag("chart_clock"));
  visible("chart_age_ms",flag("chart_clock"));
  visible("subdivision",flag("chart_clock")||flag("map_view")||(flag("rhythm")&&!flag("rhythm_holds")&&obs_data_get_int(d,"reference_bpm")>0));
  visible("tablet_path",flag("tablet"));visible("tablet_height",flag("tablet"));
  const bool panel=str("beatmap_artwork_mode")!="off"&&!str("beatmap_artwork_mode").empty();
  const bool art=panel||flag("beatmap_artwork_full_theme")||flag("beatmap_artwork_palette")||flag("beatmap_artwork_backdrop");
  const bool telemetry=art||flag("tosu")||flag("map_view")||flag("reaction_feed")||flag("practice_attempts")||flag("chart_clock");
  visible("beatmap_artwork_height",panel);
  visible("beatmap_artwork_strength",art);
  visible("beatmap_artwork_palette",!flag("beatmap_artwork_full_theme"));
  visible("telemetry_provider",telemetry);
  visible("tosu_port",telemetry&&str("telemetry_provider")!="sc"&&str("telemetry_provider")!="appbridge");
  visible("sc_port",telemetry&&str("telemetry_provider")=="sc");
  return changed;
}
void wire_context(obs_properties_t* p,std::initializer_list<const char*> names){
  for(auto* name:names)if(auto* prop=obs_properties_get(p,name))
    obs_property_set_modified_callback(prop,contextual_properties);
}
bool preset_full_changed(obs_properties_t* p,obs_property_t* prop,obs_data_t* d){
  const std::string preset=obs_data_get_string(d,"preset");
  if(const auto* game=find_game_preset(preset)){
    obs_data_set_string(d,"companion_deck",preset=="clone_hero"?"guitar":
      (preset=="usc"||preset=="iidx"||preset=="popn"||preset.rfind("pump_",0)==0||preset.rfind("dance_",0)==0)?"arcade":"keys");
    obs_data_set_string(d,"keys",game->keys);obs_data_set_string(d,"positions",game->positions);
    obs_data_set_int(d,"columns",game->columns);obs_data_set_string(d,"key_colors",game->colors);
    obs_data_set_int(d,"key_width",game->width);obs_data_set_int(d,"key_height",game->height);
    obs_data_set_int(d,"gap",8);obs_data_set_int(d,"radius",18);obs_data_set_int(d,"key_font_size",13);
    obs_data_set_int(d,"trail_height",game->trail);obs_data_set_int(d,"trail_ms",750);
    obs_data_set_string(d,"trail_direction","up");obs_data_set_bool(d,"trail_fade",true);
    obs_data_set_string(d,"style",game->style);obs_data_set_string(d,"animation",game->animation);
    obs_data_set_string(d,"trail_fx",game->trail_fx);obs_data_set_int(d,"trail_density",5);
    obs_data_set_int(d,"trail_strength",100);obs_data_set_int(d,"animation_strength",100);
    obs_data_set_int(d,"animation_ms",160);obs_data_set_int(d,"release_ms",90);
    obs_data_set_bool(d,"show_keys",true);obs_data_set_bool(d,"counts",game->counts);
    obs_data_set_bool(d,"graph",game->graph);obs_data_set_bool(d,"stats",game->graph);
    obs_data_set_bool(d,"rhythm",true);obs_data_set_bool(d,"rhythm_holds",game->holds);
    obs_data_set_int(d,"rhythm_seconds",game->history);obs_data_set_int(d,"rhythm_row",14);
    obs_data_set_int(d,"reference_bpm",0);
    obs_data_set_int(d,"idle",0xff302b2b);obs_data_set_int(d,"active",0xffbd9769);
    obs_data_set_int(d,"ink",0xfff6f6f6);obs_data_set_int(d,"graph_color",0xffbd9769);
    obs_data_set_string(d,"preset","custom");
    contextual_properties(p,prop,d);return true;
  }
  const char* keys=nullptr;const char* positions="";int columns=4;
  const bool taiko=preset=="taiko"||preset=="taiko_fj";
  const bool catch_mode=preset=="catch"||preset=="catch_zx";
  if(taiko){
    keys=preset=="taiko"?"z:KAT L,x:DON L,c:DON R,v:KAT R":"d:KAT L,f:DON L,j:DON R,k:KAT R";
  }else if(catch_mode){
    keys=preset=="catch"?"Left:←,Right:→,Shift:DASH":"z:←,x:→,Shift:DASH";
    positions="0:0,3:0,1:0:2";columns=4;
  }else if(preset=="osu"){keys="z:Z,x:X,Mouse1:M1,Mouse2:M2";}
  else if(preset=="pad"){keys="Pad0:B0,Pad1:B1,Pad2:B2,Pad3:B3,Pad4:B4,Pad5:B5,Pad6:B6,Pad7:B7";}
  else if(preset=="pad_axis"){keys="PadAxis0-:←,PadAxis0+:→,PadAxis1-:↑,PadAxis1+:↓,Pad0:B0,Pad1:B1,Pad2:B2,Pad3:B3";positions="0:1,2:1,1:0,1:2,4:2,5:1,3:1,4:0";columns=6;}
  else if(preset=="mania4"){keys="d:D,f:F,j:J,k:K";}
  else if(preset=="mania7"){keys="s:S,d:D,f:F,space:SP,j:J,k:K,l:L";columns=7;}
  else if(preset=="dance"){keys="Left:←,Down:↓,Up:↑,Right:→";}
  else if(preset=="wasd"){keys="w:W,a:A,s:S,d:D,space:SP,Shift:SHIFT,Mouse1:M1,Mouse2:M2";
    positions="1:0,0:1,1:1,2:1,0:2:3,3:1,4:0,5:0";columns=6;}
  else if(preset=="mania6"){keys="s:S,d:D,f:F,j:J,k:K,l:L";columns=6;}
  else if(preset=="mania9"){keys="a:A,s:S,d:D,f:F,space:SP,j:J,k:K,l:L,semicolon:;";columns=9;}
  else if(preset=="numpad"){keys="KP_7:7,KP_8:8,KP_9:9,KP_4:4,KP_5:5,KP_6:6,KP_1:1,KP_2:2,KP_3:3,KP_0:0,KP_Decimal:.";positions="0:0,1:0,2:0,0:1,1:1,2:1,0:2,1:2,2:2,0:3:2,2:3";columns=3;}
  if(!keys)return false;
  obs_data_set_string(d,"keys",keys);obs_data_set_int(d,"columns",columns);
  obs_data_set_string(d,"positions",positions);
  obs_data_set_string(d,"key_colors","");
  obs_data_set_bool(d,"rhythm_holds",catch_mode);
  obs_data_set_string(d,"companion_deck",taiko?"drums":"keys");
  if(taiko||catch_mode){
    // These are complete mode-oriented starting layouts, not game configuration.
    obs_data_set_bool(d,"show_keys",true);
    obs_data_set_bool(d,"rhythm",true);
    obs_data_set_int(d,"rhythm_seconds",taiko?4:6);
    obs_data_set_int(d,"rhythm_row",16);
    obs_data_set_int(d,"reference_bpm",0);
    obs_data_set_int(d,"key_width",taiko?78:70);
    obs_data_set_int(d,"key_height",taiko?140:56);
    obs_data_set_int(d,"key_font_size",taiko?14:16);
    obs_data_set_int(d,"gap",8);
    obs_data_set_int(d,"radius",taiko?32:18);
    obs_data_set_string(d,"style",taiko?"taiko-drum":"soft");
    obs_data_set_string(d,"animation",taiko?"punch":"bounce");
    obs_data_set_string(d,"trail_fx",taiko?"sparks":"ribbon");
    obs_data_set_int(d,"trail_strength",100);obs_data_set_int(d,"trail_density",5);
    obs_data_set_int(d,"animation_strength",100);
    obs_data_set_int(d,"animation_ms",taiko?160:140);
    obs_data_set_int(d,"release_ms",taiko?70:100);
    obs_data_set_int(d,"trail_height",taiko?80:48);
    obs_data_set_int(d,"trail_ms",taiko?600:750);
    obs_data_set_string(d,"trail_direction","up");
    obs_data_set_bool(d,"trail_fade",true);
    obs_data_set_bool(d,"counts",taiko);
    obs_data_set_bool(d,"graph",taiko);
    obs_data_set_bool(d,"stats",taiko);
    obs_data_set_int(d,"idle",taiko?0xff322a28:0xff302b25);
    obs_data_set_int(d,"active",taiko?0xff6450ee:0xff81c98a);
    obs_data_set_int(d,"graph_color",taiko?0xff6450ee:0xff81c98a);
    obs_data_set_int(d,"ink",0xfff5f5f5);
    obs_data_set_string(d,"key_colors",taiko?"#3285CE,#E34C46,#E34C46,#3285CE":"#327AB5,#327AB5,#D39137");
  }
  // A preset fills editable settings, rather than permanently locking them.
  obs_data_set_string(d,"preset","custom");
  contextual_properties(p,prop,d);return true;
}
bool preset_changed(obs_properties_t* p,obs_property_t* prop,obs_data_t* d){
  if(!obs_data_get_bool(d,"preset_layout_only"))return preset_full_changed(p,prop,d);
  const auto previous=parse_bindings(obs_data_get_string(d,"keys"));
  const auto previous_colors=parse_colors(obs_data_get_string(d,"key_colors"));
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> temp(obs_data_create(),obs_data_release);
  obs_data_apply(temp.get(),d);
  if(!preset_full_changed(p,prop,temp.get()))return false;
  const auto next=parse_bindings(obs_data_get_string(temp.get(),"keys"));
  std::string accents;
  for(size_t i=0;i<next.size();++i){
    if(i)accents+=',';
    for(size_t j=0;j<previous.size()&&j<previous_colors.size();++j)
      if(lower(next[i].name)==lower(previous[j].name)&&previous_colors[j]){
        const auto c=*previous_colors[j];char buf[10];std::snprintf(buf,sizeof buf,"#%02x%02x%02x%02x",c&255,(c>>8)&255,(c>>16)&255,c>>24);accents+=buf;break;
      }
  }
  for(auto* key:{"keys","positions","companion_deck","preset"})obs_data_set_string(d,key,obs_data_get_string(temp.get(),key));
  obs_data_set_int(d,"columns",obs_data_get_int(temp.get(),"columns"));
  obs_data_set_string(d,"key_colors",accents.c_str());
  contextual_properties(p,prop,d);return true;
}
bool gui_thread(){auto* app=qobject_cast<QApplication*>(QCoreApplication::instance());return app&&QThread::currentThread()==app->thread();}
bool workshop_button(obs_properties_t*,obs_property_t*,void* data){
  if(!data||!gui_thread())return false;
  std::unique_ptr<obs_source_t,decltype(&obs_source_release)> source(obs_source_get_ref(static_cast<Overlay*>(data)->source),obs_source_release);
  if(!source||obs_source_removed(source.get()))return false;
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> settings(obs_source_get_settings(source.get()),obs_data_release);
  auto fingerprint=[](obs_data_t* d){
    std::vector<std::string> fields;
    for(auto* key:{"character_preset","character_recipe","character_seed","character_marking","character_accessory"})fields.emplace_back(obs_data_get_string(d,key));
    fields.emplace_back(std::to_string(obs_data_get_bool(d,"character_override")));
    fields.emplace_back(std::to_string(obs_data_get_int(d,"companion_coat")));
    fields.emplace_back(std::to_string(obs_data_get_int(d,"companion_eyes")));
    return fields;
  };
  const auto original=fingerprint(settings.get());
  CharacterRecipe initial{"My character",make_character(original[0],original[2],obs_data_get_bool(settings.get(),"character_override"),
    uint32_t(obs_data_get_int(settings.get(),"companion_coat")),uint32_t(obs_data_get_int(settings.get(),"companion_eyes")),original[3],original[4])};
  if(original[0]=="workshop"&&original[1].size()<=16384)
    if(auto r=decode_recipe(QByteArray::fromStdString(original[1])))initial=*r;
  auto result=character_workshop(initial,QApplication::activeWindow());
  if(!result||obs_source_removed(source.get()))return false;
  // The dialog edits an isolated draft. Don't overwrite another editor's change.
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> current(obs_source_get_settings(source.get()),obs_data_release);
  if(fingerprint(current.get())!=original){
    QMessageBox::warning(QApplication::activeWindow(),"Character changed","The source changed while Workshop was open. Reopen Workshop to avoid overwriting it.");return false;
  }
  auto raw=encode_recipe(*result);if(!decode_recipe(raw))return false;
  obs_data_set_string(current.get(),"character_recipe",raw.constData());
  obs_data_set_string(current.get(),"character_preset","workshop");
  obs_source_update(source.get(),nullptr);return true;
}
bool keyboard_palette_button(obs_properties_t*,obs_property_t*,void* data){
  if(!data||!gui_thread())return false;
  std::unique_ptr<obs_source_t,decltype(&obs_source_release)> source(obs_source_get_ref(static_cast<Overlay*>(data)->source),obs_source_release);
  if(!source||obs_source_removed(source.get()))return false;
  auto path=QFileDialog::getOpenFileName(QApplication::activeWindow(),"Import KuroCat keyboard colors",QString(),"KuroCat keyboard (*.kurokb *.json)");
  if(path.isEmpty())return false;
  QFile f(path);
  std::optional<KeyboardPalette> palette;
  if(f.open(QIODevice::ReadOnly)&&f.size()<=128*1024)palette=import_kurokb_palette(f.read(128*1024+1));
  if(!palette){QMessageBox::warning(QApplication::activeWindow(),"Keyboard colors","Invalid or unsupported KuroCat keyboard palette.");return false;}
  if(QMessageBox::question(QApplication::activeWindow(),"Import colors","Apply the key, pressed and text colors? Layout, per-key accents, input bindings and other settings are preserved. KuroCat keyboard geometry and textures are not imported.")!=QMessageBox::Yes)return false;
  if(obs_source_removed(source.get()))return false;
  auto* draft=obs_data_create();
  obs_data_set_int(draft,"idle",palette->idle);obs_data_set_int(draft,"active",palette->active);obs_data_set_int(draft,"ink",palette->ink);
  obs_source_update(source.get(),draft);obs_data_release(draft);return true;
}
bool font_button(obs_properties_t*,obs_property_t*,void* data){
  if(!data||!gui_thread())return false;
  std::unique_ptr<obs_source_t,decltype(&obs_source_release)> source(obs_source_get_ref(static_cast<Overlay*>(data)->source),obs_source_release);
  if(!source)return false;
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> settings(obs_source_get_settings(source.get()),obs_data_release);
  const auto original=QString::fromUtf8(obs_data_get_string(settings.get(),"font"));
  bool ok=false;
  const auto selected=QFontDialog::getFont(&ok,QFont(original),QApplication::activeWindow(),"Select label font");
  if(!ok||obs_source_removed(source.get())||original!=QString::fromUtf8(obs_data_get_string(settings.get(),"font")))return false;
  obs_data_set_string(settings.get(),"font",selected.family().toUtf8().constData());obs_source_update(source.get(),nullptr);return true;
}
bool seed_action(obs_properties_t*,obs_property_t* property,void* data){
  if(!data||!gui_thread())return false;
  std::unique_ptr<obs_source_t,decltype(&obs_source_release)> source(obs_source_get_ref(static_cast<Overlay*>(data)->source),obs_source_release);
  if(!source||obs_source_removed(source.get()))return false;
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> settings(obs_source_get_settings(source.get()),obs_data_release);
  if(std::string(obs_data_get_string(settings.get(),"character_preset"))!="seeded")return false;
  const std::string current=obs_data_get_string(settings.get(),"character_seed");
  const std::string action=obs_property_name(property);
  if(action=="copy_seed"){QApplication::clipboard()->setText(QString::fromStdString(current));return false;}
  std::string next;
  if(action=="previous_seed")next=obs_data_get_string(settings.get(),"character_previous_seed");
  else if(action=="shuffle_seed")next=QString::number(QRandomGenerator::global()->generate64(),16).toStdString();
  if(next.empty()||next==current)return false;
  obs_data_set_string(settings.get(),"character_previous_seed",current.c_str());
  obs_data_set_string(settings.get(),"character_seed",next.c_str());
  obs_source_update(source.get(),nullptr);return true;
}
bool appearance_changed(obs_properties_t*,obs_property_t*,obs_data_t* d){
  const std::string style=obs_data_get_string(d,"appearance");
  uint32_t idle,active,ink,background=0;const char* shape="solid";int radius=10,fade=120;
  if(style=="rose"){idle=0xe02b2636;active=0xffb8a0f5;ink=0xfff8f4ff;shape="soft";radius=14;}
  else if(style=="arcade"){idle=0xe02b1720;active=0xfff2cf55;ink=0xfff4f8ff;shape="outline";radius=4;}
  else if(style=="mono"){idle=0xc0202020;active=0xffeeeeee;ink=0xffbcbcbc;shape="outline";radius=8;}
  else if(style=="mint"){idle=0xde302725;active=0xff9bdcb0;ink=0xfff0fff5;shape="capsule";radius=24;}
  else if(style=="classic"){idle=0xdb272329;active=0xffc98b8b;ink=0xfff6f4f4;fade=0;}
  else return false;
  obs_data_set_int(d,"idle",idle);obs_data_set_int(d,"active",active);
  obs_data_set_int(d,"ink",ink);obs_data_set_int(d,"background",background);
  obs_data_set_int(d,"graph_color",active);obs_data_set_int(d,"radius",radius);
  obs_data_set_string(d,"style",shape);obs_data_set_int(d,"release_ms",fade);
  obs_data_set_bool(d,"trail_fade",style!="classic");
  obs_data_set_string(d,"appearance","custom");
  return true;
}
obs_properties_t* props(void* data);
namespace {
struct GalleryChoice {std::string key,value;QString title;};
using DataPtr=std::unique_ptr<obs_data_t,decltype(&obs_data_release)>;
DataPtr gallery_patch(const GalleryChoice& choice){
  DataPtr patch(obs_data_create(),obs_data_release);
  obs_data_set_string(patch.get(),choice.key.c_str(),choice.value.c_str());
  if(choice.key=="appearance"&&!appearance_changed(nullptr,nullptr,patch.get()))return {nullptr,obs_data_release};
  return patch;
}
// Use the same palette application and native raster path as the source.
// The demo uses synthetic lane labels and presses, not live capture/history.
QImage gallery_preview(const Settings& base,const GalleryChoice& choice,int phase){
  RenderState state;auto& c=state.cfg;c=base;
  c.bindings=parse_bindings("z:Z,x:X");c.layout=make_layout(2,2,"");
  c.colors.clear();c.art_specs.clear();state.artwork.resize(2);
  c.width=84;c.height=74;c.gap=12;c.trail=100;c.show_keys=true;
  c.stats=c.graph=c.rhythm=c.tosu=c.map_view=c.tablet=false;c.counts=false;
  c.artwork_mode="off";c.artwork_palette=c.artwork_full_theme=c.artwork_backdrop=false;
  c.publish_only=false;c.key_font_size=0;
  // Normalize the comparison to expose the chosen effect even if the
  // current source has disabled or zero-strength motion/trails.
  if(choice.key=="appearance"){
    auto patch=gallery_patch(choice);if(!patch)return {};
    c.style=obs_data_get_string(patch.get(),"style");
    c.idle=uint32_t(obs_data_get_int(patch.get(),"idle"));c.active=uint32_t(obs_data_get_int(patch.get(),"active"));
    c.ink=uint32_t(obs_data_get_int(patch.get(),"ink"));c.bg=uint32_t(obs_data_get_int(patch.get(),"background"));
    c.radius=int(obs_data_get_int(patch.get(),"radius"));c.release_ms=int(obs_data_get_int(patch.get(),"release_ms"));
    c.trail_fade=obs_data_get_bool(patch.get(),"trail_fade");
  }else if(choice.key=="style")c.style=choice.value;
  else if(choice.key=="animation"){c.animation=choice.value;c.animation_strength=100;c.animation_ms=320;c.trail_fx="solid";}
  else if(choice.key=="trail_fx"){c.trail_fx=choice.value;c.trail_strength=100;c.trail_density=5;c.animation="none";c.duration=750;}
  if(c.style=="taiko-drum"){
    c.bindings=parse_bindings("z:KAT L,x:DON L,c:DON R,v:KAT R");
    c.layout=make_layout(4,4,"");state.artwork.resize(4);c.width=48;c.height=140;
    c.gap=6;c.trail=45;c.release_ms=100;c.counts=false;
  }
  state.w=c.layout.cols*(c.width+c.gap)+c.gap;state.h=state.key_area();
  state.model=Model(c.bindings.size());
  const jkps::Time now=1000+phase;
  for(int i=0;i<2;++i){
    const jkps::Time t=300+i*130;state.model.edge(i,true,t);state.model.edge(i,false,t+80);
  }
  for(int i=0;i<2;++i){
    const jkps::Time t=740+i*100;state.model.edge(i,true,t);state.model.edge(i,false,t+65);
  }
  state.model.edge(0,true,1000);
  if(phase>=180)state.model.edge(0,false,1180);
  if(phase>=300)state.model.edge(1,true,1300);
  if(phase>=450)state.model.edge(1,false,1450);
  if(c.style=="taiko-drum"&&phase>=150){
    state.model.edge(2,true,1150);
    if(phase>=280)state.model.edge(2,false,1280);
    if(phase>=320)state.model.edge(3,true,1320);
    if(phase>=480)state.model.edge(3,false,1480);
  }
  state.model.advance(now,c.duration);state.paint_time=now;
  std::unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)> surface(
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32,state.w,state.h),cairo_surface_destroy);
  if(!paint_pixels(state,surface.get()))return {};
  return QImage(cairo_image_surface_get_data(surface.get()),state.w,state.h,
                cairo_image_surface_get_stride(surface.get()),QImage::Format_ARGB32_Premultiplied).copy();
}
// Composite transparent native pixels onto a neutral checker stage.
// This is presentation-only: the actual overlay remains transparent.
QPixmap gallery_card(const QImage& image,QSize size){
  if(image.isNull())return {};
  QPixmap stage(size);stage.fill(QColor("#24252b"));
  QPainter painter(&stage);
  for(int y=0;y<size.height();y+=12)for(int x=0;x<size.width();x+=12)
    if((x/12+y/12)%2)painter.fillRect(x,y,12,12,QColor("#303138"));
  auto fit=image.scaled(size-QSize(8,8),Qt::KeepAspectRatio,Qt::SmoothTransformation);
  painter.drawImage((size.width()-fit.width())/2,(size.height()-fit.height())/2,fit);
  return stage;
}
// Full saved-layout preview, with the same settings reader and painter
// as an actual overlay, but no capture, network or persistent extraction.
QImage saved_skin_preview(const QByteArray& bytes,QString& error){
  QTemporaryDir assets;
  if(!assets.isValid()){error="Could not create temporary preview directory.";return {};}
  DataPtr settings(obs_data_create(),obs_data_release);defaults(settings.get());
  if(!import_skin(bytes,assets.path(),settings.get(),error))return {};
  RenderState state;state.cfg=read_settings(settings.get(),false);
  auto& c=state.cfg;
  c.publish_only=false;c.tosu=c.map_view=c.tablet=false;c.artwork_mode="off";
  c.artwork_palette=c.artwork_backdrop=c.artwork_full_theme=false;
  state.w=c.show_keys?c.layout.cols*(c.width+c.gap)+c.gap:1;
  if(c.stats)state.w=std::max(state.w,300);
  if(c.graph)state.w=std::max(state.w,240);
  if(c.rhythm)state.w=std::max(state.w,340);
  state.h=std::max(1,state.key_area()+state.graph_area()+state.rhythm_area()+(c.stats?64:0));
  state.model=Model(c.bindings.size());state.artwork.resize(c.bindings.size());
  for(size_t i=0;i<c.bindings.size();++i){
    const auto& spec=c.art_specs[i];
    int w=c.layout.slots[i].span*(c.width+c.gap)-c.gap,h=c.height;
    if(!spec.replace){w=std::max(1,w-12);h=std::max(1,int(h*(spec.label?(c.counts?.40:.55):(c.counts?.57:.84))));}
    state.artwork[i]=prepare_svg(spec,w,h);
    const auto t=jkps::Time(100+i*20);
    state.model.edge(i,true,t);state.model.edge(i,false,t+10);
  }
  for(size_t i=0;i<c.bindings.size();i+=2)state.model.edge(i,true,950+jkps::Time(i));
  state.model.advance(1000,c.duration);state.paint_time=1000;
  const double scale=std::min({1.,720./state.w,480./state.h});
  int w=std::max(1,int(std::ceil(state.w*scale))),h=std::max(1,int(std::ceil(state.h*scale)));
  std::unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)> surface(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,w,h),cairo_surface_destroy);
  cairo_surface_set_device_scale(surface.get(),scale,scale);
  if(!paint_pixels(state,surface.get())){error="Could not render skin preview.";return {};}
  return QImage(cairo_image_surface_get_data(surface.get()),w,h,cairo_image_surface_get_stride(surface.get()),QImage::Format_ARGB32_Premultiplied).copy();
}
bool skin_library_button(obs_properties_t*,obs_property_t*,void* data){
  if(!data||!qobject_cast<QApplication*>(QCoreApplication::instance())||
     QThread::currentThread()!=QCoreApplication::instance()->thread())return false;
  auto& o=*static_cast<Overlay*>(data);
  std::unique_ptr<obs_source_t,decltype(&obs_source_release)> source(obs_source_get_ref(o.source),obs_source_release);
  if(!source||obs_source_removed(source.get()))return false;
  DataPtr original_settings(obs_source_get_settings(source.get()),obs_data_release);
  if(!original_settings)return false;
  const std::string original=obs_data_get_json_with_defaults(original_settings.get());
  const auto local_data=QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
  if(local_data.isEmpty())return false;
  const auto directory=local_data+"/jkps/skins";
  QDialog dialog(QApplication::activeWindow());dialog.setObjectName("jkpsSkinLibrary");dialog.setWindowTitle("Local skin library");
  auto* root=new QVBoxLayout(&dialog);
  auto* info=new QLabel("Save or add portable skins locally, preview their saved layout and choose which components to apply. Favorites and saves are library changes; Cancel only cancels source changes.");
  info->setWordWrap(true);root->addWidget(info);
  auto* tools=new QHBoxLayout;
  auto* save=new QPushButton("Save current…");save->setObjectName("jkpsLibrarySave");tools->addWidget(save);
  auto* add=new QPushButton("Add skin file…");add->setObjectName("jkpsLibraryAdd");tools->addWidget(add);
  auto* favorite=new QPushButton("Unfavorite");favorite->setObjectName("jkpsLibraryFavorite");favorite->setMinimumWidth(favorite->sizeHint().width());favorite->setText("Favorite");tools->addWidget(favorite);
  tools->addStretch();root->addLayout(tools);
  auto* filters=new QHBoxLayout;
  auto* search=new QLineEdit;search->setObjectName("jkpsLibrarySearch");search->setPlaceholderText("Search skins");filters->addWidget(search,1);
  auto* only=new QCheckBox("Favorites only");only->setObjectName("jkpsLibraryFavoritesOnly");filters->addWidget(only);root->addLayout(filters);
  auto* content=new QHBoxLayout;auto* list=new QListWidget;list->setObjectName("jkpsLibraryList");content->addWidget(list,1);
  auto* preview=new QLabel;preview->setObjectName("jkpsLibraryPreview");preview->setAlignment(Qt::AlignCenter);preview->setMinimumSize(300,240);content->addWidget(preview,2);root->addLayout(content,1);
  auto* status=new QLabel;status->setWordWrap(true);root->addWidget(status);
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText("Import selected…");root->addWidget(buttons);
  QByteArray selected_bytes;QString selected_name;
  auto select=[&]{
    auto* item=list->currentItem();
    if(item&&!selected_bytes.isEmpty()&&selected_name==item->data(Qt::UserRole).toString()){
      favorite->setText(item->data(Qt::UserRole+1).toBool()?"Unfavorite":"Favorite");return;
    }
    selected_bytes.clear();selected_name.clear();preview->clear();favorite->setEnabled(false);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    if(!item){status->setText("No skin selected.");return;}
    selected_name=item->data(Qt::UserRole).toString();QString error;
    auto bytes=read_library_skin(directory,selected_name,error);
    auto picture=bytes.isEmpty()?QImage{}:saved_skin_preview(bytes,error);
    if(picture.isNull()){status->setText(error.isEmpty()?"Skin preview unavailable.":error);return;}
    selected_bytes=std::move(bytes);
    preview->setPixmap(gallery_card(picture,QSize(300,240)));
    favorite->setEnabled(true);favorite->setText(item->data(Qt::UserRole+1).toBool()?"Unfavorite":"Favorite");
    status->setText(selected_name+" — saved layout preview (synthetic input)");
    buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
  };
  auto reload=[&](const QString& requested){
    QSignalBlocker blocker(list);list->clear();int chosen=-1;
    for(auto& entry:list_library_skins(directory)){
      if((only->isChecked()&&!entry.favorite)||!entry.name.contains(search->text(),Qt::CaseInsensitive))continue;
      auto* item=new QListWidgetItem((entry.favorite?QString("★ "):QString())+entry.name,list);
      item->setData(Qt::UserRole,entry.name);item->setData(Qt::UserRole+1,entry.favorite);
      if(entry.name==requested)chosen=list->count()-1;
    }
    list->setCurrentRow(chosen>=0?chosen:list->count()?0:-1);select();
  };
  auto report=[&](const QString& error){QMessageBox::warning(&dialog,"Skin library",error);};
  QObject::connect(list,&QListWidget::currentRowChanged,&dialog,[&]{select();});
  QObject::connect(search,&QLineEdit::textChanged,&dialog,[&]{auto name=selected_name;reload(name);});
  QObject::connect(only,&QCheckBox::toggled,&dialog,[&]{auto name=selected_name;reload(name);});
  QObject::connect(favorite,&QPushButton::clicked,&dialog,[&]{
    if(!list->currentItem())return;
    auto name=selected_name;QString error;
    if(!set_library_favorite(directory,name,!list->currentItem()->data(Qt::UserRole+1).toBool(),error)){report(error);return;}
    reload(name);
  });
  auto add_bytes=[&](const QByteArray& bytes,const QString& proposed){
    bool ok=false;auto name=QInputDialog::getText(&dialog,"Name skin","Library name",QLineEdit::Normal,proposed,&ok).trimmed();
    if(!ok||name.isEmpty())return;
    QString error;
    if(!save_library_skin(directory,name,bytes,error)){report(error);return;}
    search->clear();only->setChecked(false);reload(name);
  };
  QObject::connect(save,&QPushButton::clicked,&dialog,[&]{
    if(obs_source_removed(source.get())){report("Source unavailable.");return;}
    DataPtr current(obs_source_get_settings(source.get()),obs_data_release);QString error;
    auto bytes=export_skin(current.get(),error);
    if(bytes.isEmpty()){report(error);return;}
    add_bytes(bytes,QString::fromUtf8(obs_source_get_name(source.get())));
  });
  QObject::connect(add,&QPushButton::clicked,&dialog,[&]{
    auto path=QFileDialog::getOpenFileName(&dialog,"Add local skin",QString(),"JKPS skins (*.jkps-skin);;JSON (*.json)");
    if(path.isEmpty())return;
    auto raw=read_regular_file(path.toStdString(),max_skin_bytes);
    if(raw.empty()){report("Skin is unreadable or too large.");return;}
    add_bytes(QByteArray(reinterpret_cast<const char*>(raw.data()),qsizetype(raw.size())),QFileInfo(path).completeBaseName());
  });
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  reload({});dialog.resize(690,430);
  if(dialog.exec()!=QDialog::Accepted||selected_bytes.isEmpty()||obs_source_removed(source.get()))return false;
  auto parts=choose_skin_parts(QApplication::activeWindow());
  if(!unsigned(parts)||obs_source_removed(source.get()))return false;
  DataPtr current(obs_source_get_settings(source.get()),obs_data_release);
  if(!current||original!=obs_data_get_json_with_defaults(current.get())){
    QMessageBox::warning(QApplication::activeWindow(),"Skin library","Source settings changed. Reopen the library to apply to the current source.");return false;
  }
  auto* path=obs_module_config_path("skin-assets");QString error;
  const bool applied=import_skin(selected_bytes,QString::fromUtf8(path?path:""),current.get(),error,parts);bfree(path);
  if(!applied){QMessageBox::warning(QApplication::activeWindow(),"Skin library",error);return false;}
  obs_source_update(source.get(),nullptr);return true;
}
using SetupSource=std::unique_ptr<obs_source_t,decltype(&obs_source_release)>;
struct SceneHudState {
  obs_source_t* parent;
  std::string uuid;
  bool parent_visible=false;
  std::set<std::string> existing;
};
SceneHudState scene_hud_state(obs_scene_t* scene,obs_source_t* parent){
  SceneHudState result{parent,obs_source_get_uuid(parent),false,{}};
  if(!scene)return result;
  obs_scene_enum_items(scene,[](obs_scene_t*,obs_sceneitem_t* item,void* p){
    auto& state=*static_cast<SceneHudState*>(p);
    auto* source=obs_sceneitem_get_source(item);
    if(source==state.parent&&obs_sceneitem_visible(item))state.parent_visible=true;
    if(source&&std::string_view(obs_source_get_id(source))=="jkps.linked-hud"){
      DataPtr settings(obs_source_get_settings(source),obs_data_release);
      if(settings&&state.uuid==obs_data_get_string(settings.get(),"hud_link"))
        state.existing.insert(obs_data_get_string(settings.get(),"hud_panel"));
    }
    return true;
  },&result);
  return result;
}
bool hud_setup_button(obs_properties_t*,obs_property_t*,void* data){
  if(!data||!qobject_cast<QApplication*>(QCoreApplication::instance())||
     QThread::currentThread()!=QCoreApplication::instance()->thread())return false;
  auto& o=*static_cast<Overlay*>(data);
  SetupSource parent(obs_source_get_ref(o.source),obs_source_release);
  if(!parent||obs_source_removed(parent.get()))return false;
  DataPtr settings(obs_source_get_settings(parent.get()),obs_data_release);
  if(!settings)return false;
  const std::string original=obs_data_get_json_with_defaults(settings.get());
  RenderState base;base.cfg=read_settings(settings.get(),false);
  QDialog dialog(QApplication::activeWindow());dialog.setObjectName("jkpsHudSetup");
  dialog.setWindowTitle("Set up linked HUD panels");
  auto* root=new QVBoxLayout(&dialog);
  auto* intro=new QLabel("Choose a scene where this Overlay is already visible. New panels will be linked to this parent and stacked at the upper-left of the canvas. Existing items and their transforms are not changed; move the new panels as needed.");
  intro->setWordWrap(true);root->addWidget(intro);
  auto* scenes=new QComboBox;scenes->setObjectName("jkpsHudSetupScene");root->addWidget(scenes);
  struct ScenePicker{QComboBox* combo;obs_source_t* parent;};
  ScenePicker picker{scenes,parent.get()};
  obs_enum_scenes([](void* p,obs_source_t* source){
    auto& picker=*static_cast<ScenePicker*>(p);
    if(!obs_source_is_group(source)&&scene_hud_state(obs_scene_from_source(source),picker.parent).parent_visible)
      picker.combo->addItem(QString::fromUtf8(obs_source_get_name(source)),QString::fromUtf8(obs_source_get_uuid(source)));
    return true;
  },&picker);
  auto* list=new QListWidget;list->setObjectName("jkpsHudSetupPanels");root->addWidget(list,1);
  auto* transparent=new QCheckBox("Make the parent data-only (all scenes)");transparent->setObjectName("jkpsHudSetupDataOnly");
  transparent->setToolTip("This changes the parent source globally, not just the chosen scene. Its visibility eye must stay enabled.");
  root->addWidget(transparent);
  auto* note=new QLabel;note->setWordWrap(true);root->addWidget(note);
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText("Create selected");root->addWidget(buttons);
  auto target=[&]{return SetupSource(scenes->currentIndex()>=0?obs_get_source_by_uuid(scenes->currentData().toString().toUtf8().constData()):nullptr,obs_source_release);};
  auto enabled=[&]{
    bool selected=false;
    for(int i=0;i<list->count();++i)selected|=list->item(i)->checkState()==Qt::Checked&&list->item(i)->flags().testFlag(Qt::ItemIsUserCheckable);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(scenes->count()>0&&(selected||transparent->isChecked()));
  };
  auto reload=[&]{
    QSignalBlocker blocker(list);list->clear();
    auto scene=target();
    auto current=scene_hud_state(scene?obs_scene_from_source(scene.get()):nullptr,parent.get());
    for(size_t i=0;i<std::size(hud_panels);++i){
      const std::string_view panel=hud_panels[i];
      const bool exists=current.existing.contains(hud_panels[i]);
      auto projection=hud_projection(base,panel,340);
      const bool available=projection.hud_message.empty();
      QString label=hud_labels[i];
      if(exists)label+=" (already linked)";
      else if(!available)label+=" — "+QString::fromStdString(projection.hud_message);
      auto* item=new QListWidgetItem(label,list);
      item->setData(Qt::UserRole,QString::fromUtf8(hud_panels[i]));
      if(exists||!available){
        item->setFlags(item->flags()&~Qt::ItemIsUserCheckable);
        item->setCheckState(exists?Qt::Checked:Qt::Unchecked);
      }else{
        item->setFlags(item->flags()|Qt::ItemIsUserCheckable);
        item->setCheckState(panel=="stats"||panel=="input"?Qt::Checked:Qt::Unchecked);
      }
    }
    note->setText(scenes->count()?"Optional telemetry, artwork and tablet panels require their parent features to be enabled. Existing linked panels are not duplicated. New panels may overlap other scene items.":"Add this Overlay to a scene and enable its visibility eye, then reopen setup.");
    enabled();
  };
  QObject::connect(scenes,&QComboBox::currentIndexChanged,&dialog,[&]{reload();});
  QObject::connect(list,&QListWidget::itemChanged,&dialog,[&]{enabled();});
  QObject::connect(transparent,&QCheckBox::toggled,&dialog,[&]{enabled();});
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  reload();dialog.resize(640,500);
  if(dialog.exec()!=QDialog::Accepted||obs_source_removed(parent.get()))return false;
  auto report=[&](const QString& message){QMessageBox::warning(QApplication::activeWindow(),"Linked HUD setup",message);};
  auto scene=target();
  auto* target_scene=scene?obs_scene_from_source(scene.get()):nullptr;
  if(!target_scene||obs_source_removed(scene.get())||!scene_hud_state(target_scene,parent.get()).parent_visible){
    report("The selected scene or visible parent is no longer available.");return false;
  }
  settings.reset(obs_source_get_settings(parent.get()));
  if(!settings||original!=obs_data_get_json_with_defaults(settings.get())){
    report("The parent settings changed. Reopen setup to use the current layout.");return false;
  }
  auto current=scene_hud_state(target_scene,parent.get());
  struct NewPanel{SetupSource source;int width,height;};
  std::vector<NewPanel> pending;
  for(int i=0;i<list->count();++i){
    auto* item=list->item(i);
    if(!item->flags().testFlag(Qt::ItemIsUserCheckable)||item->checkState()!=Qt::Checked)continue;
    auto panel=item->data(Qt::UserRole).toString().toStdString();
    if(current.existing.contains(panel))continue;
    auto projection=hud_projection(base,panel,340);
    if(!projection.hud_message.empty())continue;
    DataPtr d(obs_data_create(),obs_data_release);
    obs_data_set_string(d.get(),"hud_link",current.uuid.c_str());
    obs_data_set_string(d.get(),"hud_panel",panel.c_str());
    obs_data_set_int(d.get(),"hud_width",340);
    const auto stem=std::string(obs_source_get_name(parent.get()))+" · "+panel;
    std::string name=stem;
    for(int suffix=2;suffix<=100;++suffix){
      SetupSource existing(obs_get_source_by_name(name.c_str()),obs_source_release);
      if(!existing)break;
      name=stem+" "+std::to_string(suffix);
    }
    SetupSource created(obs_source_create("jkps.linked-hud",name.c_str(),d.get(),nullptr),obs_source_release);
    if(!created){report("Could not create a linked panel. No scene items were added.");return false;}
    pending.push_back({std::move(created),projection.w,projection.h});
  }
  obs_video_info video{};
  if(!pending.empty()&&(!obs_get_video_info(&video)||video.base_width<32||video.base_height<32)){
    report("The OBS canvas is not ready.");return false;
  }
  if(!pending.empty()){
    int widest=1,total=0;
    for(auto& p:pending){widest=std::max(widest,p.width);total+=p.height;}
    const float gap=8.f,margin=8.f;
    const float scale=std::min({1.f,(video.base_width-2*margin)/widest,
      (video.base_height-2*margin-gap*(pending.size()-1))/total});
    if(scale<=0){report("The canvas is too small for this arrangement.");return false;}
    std::vector<obs_sceneitem_t*> added;added.reserve(pending.size());
    float y=margin;
    for(auto& p:pending){
      auto* item=obs_scene_add(target_scene,p.source.get());
      if(!item){
        for(auto* own:added)obs_sceneitem_remove(own);
        report("Could not add every panel. Newly added items were removed.");return false;
      }
      added.push_back(item);
      vec2 pos{margin,y},size{scale,scale};
      obs_sceneitem_set_alignment(item,OBS_ALIGN_LEFT|OBS_ALIGN_TOP);
      obs_sceneitem_set_pos(item,&pos);obs_sceneitem_set_scale(item,&size);
      y+=p.height*scale+gap;
    }
  }
  if(transparent->isChecked()&&!obs_data_get_bool(settings.get(),"publish_only")){
    DataPtr patch(obs_data_create(),obs_data_release);
    obs_data_set_bool(patch.get(),"publish_only",true);
    obs_source_update(parent.get(),patch.get());return true;
  }
  return false; // no parent properties changed
}
bool visual_gallery(obs_properties_t*,obs_property_t*,void* data){
  if(!data||!qobject_cast<QApplication*>(QCoreApplication::instance())||
     QThread::currentThread()!=QCoreApplication::instance()->thread())return false;
  auto& o=*static_cast<Overlay*>(data);
  std::unique_ptr<obs_source_t,decltype(&obs_source_release)> source(obs_source_get_ref(o.source),obs_source_release);
  if(!source||obs_source_removed(source.get()))return false;
  DataPtr settings(obs_source_get_settings(source.get()),obs_data_release);
  const std::string original=obs_data_get_json_with_defaults(settings.get());
  Settings base;
  {std::lock_guard lock(o.mutex);base=o.cfg;}
  // Derive the catalog from the actual property choices, so newly added
  // effects do not require a second independently maintained list.
  std::unique_ptr<obs_properties_t,decltype(&obs_properties_destroy)> catalog(props(nullptr),obs_properties_destroy);
  QDialog dialog(QApplication::activeWindow());dialog.setObjectName("jkpsVisualGallery");
  dialog.setWindowTitle("Appearance and effects gallery");
  auto* root=new QVBoxLayout(&dialog);
  auto* info=new QLabel("Choose a preset, key style or effect. Previews use synthetic inputs and standard demo geometry; your layout, SVG artwork and per-key colors stay unchanged.");
  info->setWordWrap(true);root->addWidget(info);
  auto* tabs=new QTabWidget;tabs->setObjectName("jkpsGalleryTabs");root->addWidget(tabs,1);
  auto* preview=new QLabel;preview->setObjectName("jkpsGalleryPreview");
  preview->setAlignment(Qt::AlignCenter);preview->setMinimumHeight(205);root->addWidget(preview);
  auto* caption=new QLabel("Select a card to preview it.");caption->setWordWrap(true);root->addWidget(caption);
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText("Apply selected");
  buttons->button(QDialogButtonBox::Ok)->setEnabled(false);root->addWidget(buttons);
  std::vector<std::vector<GalleryChoice>> choices;
  const std::pair<const char*,const char*> groups[]={{"appearance","Palettes"},{"style","Key styles"},{"animation","Press motion"},{"trail_fx","Trails"}};
  for(auto [key,title]:groups){
    auto* list=new QListWidget;list->setViewMode(QListView::IconMode);list->setResizeMode(QListView::Adjust);
    list->setMovement(QListView::Static);list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setIconSize(QSize(116,100));list->setGridSize(QSize(150,148));list->setWordWrap(true);list->setTextElideMode(Qt::ElideNone);
    list->setUniformItemSizes(true);
    auto* property=obs_properties_get(catalog.get(),key);
    auto& entries=choices.emplace_back();
    if(property)for(size_t i=0;i<obs_property_list_item_count(property);++i){
      const auto* id=obs_property_list_item_string(property,i);
      if(!id||std::string_view(id)=="custom")continue;
      GalleryChoice choice{key,id,QString::fromUtf8(obs_property_list_item_name(property,i))};
      auto* item=new QListWidgetItem(QIcon(gallery_card(gallery_preview(base,choice,90),QSize(116,100))),choice.title,list);
      item->setData(Qt::UserRole,QString::fromStdString(choice.value));item->setToolTip(choice.title);
      entries.push_back(std::move(choice));
    }
    tabs->addTab(list,title);
  }
  auto current=[&]()->const GalleryChoice*{
    auto* list=qobject_cast<QListWidget*>(tabs->currentWidget());
    int tab=tabs->currentIndex(),row=list?list->currentRow():-1;
    if(tab<0||tab>=int(choices.size())||row<0||row>=int(choices[tab].size()))return nullptr;
    return &choices[tab][row];
  };
  int phase=0;
  auto refresh=[&]{
    const auto* choice=current();buttons->button(QDialogButtonBox::Ok)->setEnabled(choice!=nullptr);
    if(!choice){preview->clear();caption->setText("Select a card to preview it.");return;}
    auto image=gallery_preview(base,*choice,phase);
    preview->setPixmap(gallery_card(image,QSize(240,200)));
    caption->setText(choice->title+" — animated demonstration");
  };
  for(int i=0;i<tabs->count();++i)QObject::connect(qobject_cast<QListWidget*>(tabs->widget(i)),&QListWidget::currentRowChanged,&dialog,[&]{phase=0;refresh();});
  QObject::connect(tabs,&QTabWidget::currentChanged,&dialog,[&]{phase=0;refresh();});
  QTimer timer;QObject::connect(&timer,&QTimer::timeout,&dialog,[&]{if(current()){phase=(phase+50)%600;refresh();}});timer.start(50);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  dialog.resize(680,620);
  if(dialog.exec()!=QDialog::Accepted||!current()||obs_source_removed(source.get()))return false;
  timer.stop();
  settings.reset(obs_source_get_settings(source.get()));
  if(!settings||original!=obs_data_get_json_with_defaults(settings.get())){
    QMessageBox::warning(QApplication::activeWindow(),"Appearance and effects gallery","The source changed while the gallery was open. Reopen the gallery to use its current settings.");return false;
  }
  auto patch=gallery_patch(*current());if(!patch)return false;
  obs_source_update(source.get(),patch.get());return true;
}
}
obs_properties_t* props(void* data){
  auto* root=obs_properties_create();auto* p=root;
  obs_properties_add_bool(p,"preset_layout_only","Load layout only (preserve styling)");
  auto* preset=obs_properties_add_list(p,"preset","Load key layout",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(preset,"Custom / current","custom");
  obs_property_list_add_string(preset,"osu! standard","osu");
  obs_property_list_add_string(preset,"osu!taiko · Z X C V","taiko");
  obs_property_list_add_string(preset,"osu!taiko · D F J K","taiko_fj");
  obs_property_list_add_string(preset,"osu!catch · arrows + Shift","catch");
  obs_property_list_add_string(preset,"osu!catch · Z X + Shift","catch_zx");
  obs_property_list_add_string(preset,"osu!mania 4K","mania4");
  obs_property_list_add_string(preset,"osu!mania 6K","mania6");
  obs_property_list_add_string(preset,"osu!mania 7K","mania7");
  obs_property_list_add_string(preset,"osu!mania 9K","mania9");
  for(const auto& game:game_presets)obs_property_list_add_string(preset,game.name,game.id);
  obs_property_list_add_string(preset,"Numpad","numpad");
  obs_property_list_add_string(preset,"StepMania / DDR","dance");
  obs_property_list_add_string(preset,"WASD + mouse","wasd");
  obs_property_list_add_string(preset,"Controller buttons 0–7","pad");
  obs_property_list_add_string(preset,"Controller axes + buttons","pad_axis");
  obs_property_set_modified_callback(preset,preset_changed);
  obs_properties_add_button2(p,"visual_layout","Edit visual layout…",layout_button,data);


  p=group(root,"input_group","Inputs and layout");
  auto* keys=obs_properties_add_text(p,"keys","Inputs (comma-separated, input:label)",OBS_TEXT_DEFAULT);
  obs_property_set_long_description(keys,"Keyboard and mouse names, Pad0 for controller button 0, PadAxis0+ or PadAxis0- for an axis direction. Controller mappings vary by device.");
  keyboard_properties(p);controller_properties(p,data);
  obs_properties_add_int_slider(p,"pad_threshold","Controller axis press threshold (%)",20,95,1);
  obs_properties_add_int(p,"columns","Automatic columns",1,16,1);
  auto* positions=obs_properties_add_text(p,"positions","Custom positions (x:y[:width], ...)",OBS_TEXT_DEFAULT);
  obs_property_set_long_description(positions,"Zero-based grid coordinates. One entry per key, in order. Leave empty for automatic layout. Example: 1:0,0:1,1:1,2:1,0:2:3");
  auto* warning=obs_properties_add_text(p,"input_warning","Check input configuration",OBS_TEXT_INFO);
  obs_property_text_set_info_type(warning,OBS_TEXT_INFO_WARNING);
  obs_property_text_set_info_word_wrap(warning,true);obs_property_set_visible(warning,false);
  auto* publish=obs_properties_add_bool(p,"publish_only","Data-only parent (transparent)");
  obs_property_set_long_description(publish,"Keep this source visible to collect inputs and publish data to Linked HUD and Companion sources, while drawing no pixels itself.");
  obs_properties_add_button2(p,"hud_setup","Set up linked HUD panels…",hud_setup_button,data);
  obs_properties_add_bool(p,"show_keys","Show keys and trails");
  obs_properties_add_int(p,"key_width","Key width",40,160,1);
  obs_properties_add_int(p,"key_height","Key height",40,140,1);
  obs_properties_add_int(p,"gap","Spacing",0,24,1);
  p=group(root,"effects_group","Animations and trails");
  obs_properties_add_int(p,"trail_height","Trail height (0 disables)",0,220,1);
  obs_properties_add_int_slider(p,"trail_ms","Trail duration (ms)",100,3000,50);
  auto* direction=obs_properties_add_list(p,"trail_direction","Trail direction",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(direction,"Up","up");obs_property_list_add_string(direction,"Down","down");
  obs_properties_add_bool(p,"trail_fade","Fade trails");
  auto* trail_fx=obs_properties_add_list(p,"trail_fx","Trail effect",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(trail_fx,"Solid (classic)","solid");
  obs_property_list_add_string(trail_fx,"Off (keep space)","off");
  obs_property_list_add_string(trail_fx,"Ghost echoes","ghost");
  obs_property_list_add_string(trail_fx,"Smear","smear");
  obs_property_list_add_string(trail_fx,"Ribbon","ribbon");
  obs_property_list_add_string(trail_fx,"Segmented sustain","segmented");
  obs_property_list_add_string(trail_fx,"Sparks","sparks");
  obs_property_list_add_string(trail_fx,"Particle burst","particles");
  obs_property_list_add_string(trail_fx,"Wave","wave");
  obs_property_list_add_string(trail_fx,"Glow wake","glow");
  obs_property_list_add_string(trail_fx,"Inertia / reverb","inertia");
  obs_property_list_add_string(trail_fx,"Timed echoes","echo");
  obs_property_list_add_string(trail_fx,"Fuzz / glitch","fuzz");
  obs_property_list_add_string(trail_fx,"Tremolo bands","tremolo");
  obs_property_list_add_string(trail_fx,"Note heads / sustains","note");
  obs_property_list_add_string(trail_fx,"Release rings","release_rings");
  obs_properties_add_int_slider(p,"trail_strength","Trail opacity (%)",0,100,5);
  auto* density=obs_properties_add_int_slider(p,"trail_density","Trail detail / particle count",1,8,1);
  obs_property_set_long_description(density,"Controls ghost echoes, segmented detail, wave resolution and particles per press.");
  obs_properties_add_int_slider(p,"release_ms","Release fade (ms)",0,500,10);
  auto* motion=obs_properties_add_list(p,"animation","Press animation",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(motion,"None (classic)","none");
  obs_property_list_add_string(motion,"Compression","compress");
  obs_property_list_add_string(motion,"Spring","spring");
  obs_property_list_add_string(motion,"Ripple","ripple");
  obs_property_list_add_string(motion,"Inner glow","glow");
  obs_property_list_add_string(motion,"Pop","pop");
  obs_property_list_add_string(motion,"Punch / squash","punch");
  obs_property_list_add_string(motion,"Bounce","bounce");
  obs_property_list_add_string(motion,"Wobble","wobble");
  obs_property_list_add_string(motion,"Flash fill","flash");
  obs_property_list_add_string(motion,"Edge pulse","edge_pulse");
  obs_property_list_add_string(motion,"Lane pulse","lane_strobe");
  obs_properties_add_int_slider(p,"animation_ms","Animation duration (ms)",80,650,10);
  obs_properties_add_int_slider(p,"animation_strength","Motion intensity (%)",0,100,5);
  p=group(root,"appearance_group","Appearance");
  obs_properties_add_button2(p,"visual_gallery","Browse appearance and effects…",visual_gallery,data);
  auto* appearance=obs_properties_add_list(p,"appearance","Load appearance",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(appearance,"Custom / current","custom");
  obs_property_list_add_string(appearance,"Classic","classic");
  obs_property_list_add_string(appearance,"Rose Quartz","rose");
  obs_property_list_add_string(appearance,"Arcade","arcade");
  obs_property_list_add_string(appearance,"Monochrome","mono");
  obs_property_list_add_string(appearance,"Mint Capsule","mint");
  obs_property_set_modified_callback(appearance,appearance_changed);
  auto* style=obs_properties_add_list(p,"style","Key style",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(style,"Solid","solid");
  obs_property_list_add_string(style,"Outline","outline");
  obs_property_list_add_string(style,"Soft gradient","soft");
  obs_property_list_add_string(style,"Capsule","capsule");
  obs_property_list_add_string(style,"Taiko drum (4 inputs)","taiko-drum");
  obs_properties_add_text(p,"font","Font family",OBS_TEXT_DEFAULT);
  obs_properties_add_button2(p,"choose_font","Choose font…",font_button,data);
  obs_properties_add_int(p,"key_font_size","Label size (0 = auto)",0,64,1);
  obs_properties_add_int_slider(p,"radius","Corner radius",0,32,1);
  obs_properties_add_button2(p,"kurokb_colors","Import KuroCat keyboard colors…",keyboard_palette_button,data);
  obs_properties_add_color_alpha(p,"idle","Idle key color");
  obs_properties_add_color_alpha(p,"active","Pressed key / trail color");
  auto* key_colors=obs_properties_add_text(p,"key_colors","Per-key colors (#RRGGBB, ...)",OBS_TEXT_DEFAULT);
  obs_property_set_long_description(key_colors,"Optional comma-separated colors in key order. Empty or invalid entries use the main pressed color. #RRGGBBAA is also supported.");
  obs_properties_add_color_alpha(p,"ink","Text color");
  obs_properties_add_color_alpha(p,"background","Background");
  p=group(root,"statistics_group","Statistics and timing");
  obs_properties_add_bool(p,"stats","Show statistics");
  obs_properties_add_bool(p,"counts","Show individual counts");
  obs_properties_add_bool(p,"graph","Show live KPS graph");
  obs_properties_add_int_slider(p,"graph_seconds","Graph history (seconds)",2,30,1);
  obs_properties_add_int_slider(p,"graph_height","Graph height",24,180,2);
  obs_properties_add_color_alpha(p,"graph_color","Graph color");
  obs_properties_add_bool(p,"rhythm","Show rhythm timeline");
  obs_properties_add_bool(p,"rhythm_holds","Timeline shows held durations instead of tap marks");
  obs_properties_add_int_slider(p,"rhythm_seconds","Timeline history (seconds)",2,12,1);
  obs_properties_add_int_slider(p,"rhythm_row","Timeline lane height",10,24,1);
  auto* bpm=obs_properties_add_int(p,"reference_bpm","Reference BPM (0 = off)",0,400,1);
  obs_property_set_long_description(bpm,"Optional visual grid anchored to the first recorded tap after reset. Not synchronized to game audio; offsets are not game judgments. Nonzero values below 30 are treated as 30 BPM.");
  auto* subdivisions=obs_properties_add_list(p,"subdivision","Grid subdivisions per beat",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
  for(int n:{1,2,3,4,5,6,7,8})obs_property_list_add_int(subdivisions,std::to_string(n).c_str(),n);
  p=group(root,"analytics_group","Linked input analytics");
  auto* analytics=obs_properties_add_list(p,"analytics_preset","Analytics profile",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(analytics,"Standard (original defaults)","standard");
  obs_property_list_add_string(analytics,"Rapid tapping · osu! / taiko","rapid");
  obs_property_list_add_string(analytics,"Chord-heavy · mania / dance","chord");
  obs_property_list_add_string(analytics,"Long holds · catch / long notes","hold");
  obs_property_list_add_string(analytics,"Custom thresholds","custom");
  obs_property_set_long_description(analytics,"All linked analytics panels use this parent's profile. Profiles are heuristics, not game accuracy or beatmap synchronization. The controls below apply only to Custom thresholds.");
  obs_properties_add_int_slider(p,"analytics_window","Custom history (seconds)",2,12,1);
  obs_properties_add_int_slider(p,"analytics_chord","Custom chord window (ms)",1,80,1);
  obs_properties_add_int_slider(p,"analytics_burst","Custom burst window (ms)",50,1000,10);
  obs_properties_add_int_slider(p,"analytics_cadence","Custom same-lane maximum gap (ms)",100,2000,10);
  obs_properties_add_int_slider(p,"analytics_stream_gap","Custom stream maximum gap (ms)",50,1000,10);
  obs_properties_add_int_slider(p,"analytics_stream_min","Custom minimum stream groups",3,16,1);
  auto* chart_clock=obs_properties_add_bool(p,"chart_clock","Chart clock estimate (optional)");
  obs_property_set_long_description(chart_clock,"Separate chart-aware grouping and grid estimates. Requires explicit sample-age assumption; delayed or unknown telemetry abstains. Original physical analytics and practice totals never change. With the rhythm timeline enabled this shows only confidence-bounded chart ticks, not the manual reference grid.");
  auto* chart_age=obs_properties_add_int(p,"chart_age_ms","Assumed maximum sample age (ms; 0 = unknown)",0,1000,1);
  obs_property_set_long_description(chart_age,"Conditional assumption about total provider sample age at receipt, not measured network delay. Use 0 if unknown. Smaller values require independently measured evidence; they do not make the game clock more accurate.");
  auto* practice=obs_properties_add_bool(p,"practice_attempts","Track beatmap attempts in practice statistics");
  obs_property_set_long_description(practice,"Uses the local telemetry provider for observed attempt boundaries. Resets only attempt metrics, never the session. In-memory records require observed start/results and no known capture gap; not official scores.");

  p=group(root,"encoder_group","Relative encoders (optional)");
  encoder_properties(p);
  p=group(root,"tablet_group","Tablet and linked aiming");
  auto* mouse_capture=obs_properties_add_bool(p,"mouse_aim_capture","Share X11 cursor position with linked Companions");
  obs_property_set_long_description(mouse_capture,"Explicit opt-in. While visible, sample the default X11 screen's cursor and primary three button states; no cursor movement or motion history. Not supported on native Wayland.");

  obs_properties_add_bool(p,"tablet","Show tablet position and pressure");
  auto* tablet=obs_properties_add_path(p,"tablet_path","Tablet evdev device",OBS_PATH_FILE,"Input event devices (*)","/dev/input/");
  obs_property_set_long_description(tablet,"Enter a pressure-capable pen event device under /dev/input, preferably a persistent by-id or by-path event link. Read only, no grabs or driver changes. OpenTabletDriver must expose a pen device (e.g. Linux Artist Mode).");
  obs_properties_add_int_slider(p,"tablet_height","Tablet panel height",60,220,5);
  p=group(root,"game_group","Game integration and artwork");
  obs_properties_add_bool(p,"reaction_feed","Share game reactions with linked Companions");
  auto* tosu=obs_properties_add_bool(p,"tosu","Show osu! telemetry");
  obs_property_set_long_description(tosu,"Read-only local telemetry. AppBridge listens directly for cooperative custom ruleset snapshots; tosu and StreamCompanion use their local services. Does not modify osu!.");
  auto* provider=obs_properties_add_list(p,"telemetry_provider","Telemetry provider",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(provider,"tosu (WebSocket v2 / HTTP fallback)","tosu");
  obs_property_list_add_string(provider,"StreamCompanion (WebSocket tokens)","sc");
  obs_property_list_add_string(provider,"AppBridge (Groove Coaster / Music Diver)","appbridge");
  obs_properties_add_int(p,"tosu_port","tosu localhost port",1,65535,1);
  obs_properties_add_int(p,"sc_port","StreamCompanion localhost port",1,65535,1);
  auto* map_view=obs_properties_add_bool(p,"map_view","Show beatmap difficulty and timing");
  obs_property_set_long_description(map_view,"Relative strain and playback cursor for tosu/StreamCompanion; AppBridge shows sampled beat, phase and audio features instead. Not audio synchronization or local input judgments.");
  auto* artwork_mode=obs_properties_add_list(p,"beatmap_artwork_mode","Beatmap artwork panel",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(artwork_mode,"Off","off");
  obs_property_list_add_string(artwork_mode,"Now playing card","card");
  obs_property_list_add_string(artwork_mode,"Artwork only","image");
  obs_properties_add_int_slider(p,"beatmap_artwork_height","Artwork panel height",80,360,4);
  auto* full_theme=obs_properties_add_bool(p,"beatmap_artwork_full_theme","Adaptive artwork theme");
  obs_property_set_long_description(full_theme,"Opt-in coordinated artwork surfaces, accents, highlights and contrast-aware key labels. Explicit per-key colors remain unchanged; the full theme takes priority over accent-only mode.");
  obs_properties_add_bool(p,"beatmap_artwork_palette","Use artwork accent colors");
  obs_properties_add_int_slider(p,"beatmap_artwork_strength","Artwork accent strength",0,100,5);
  obs_properties_add_bool(p,"beatmap_artwork_backdrop","Blurred artwork behind statistics and map panels");
  p=group(root,"skin_group","Skin files");
  obs_properties_add_button2(p,"skin_library","Browse local skin library…",skin_library_button,data);
  obs_properties_add_button2(p,"import_skin","Import skin…",import_skin_button,data);
  obs_properties_add_button2(p,"export_skin","Export skin…",export_skin_button,data);
  obs_properties_add_button2(p,"reload_svg","Reload SVG artwork",reload_art_button,data);
  obs_properties_add_button2(root,"reset","Reset statistics",reset_button,data);
  obs_property_set_long_description(preset,"Loads editable input layout. Specialized presets also set recommended appearance and effects unless Layout only is enabled.");
  wire_context(root,{"keys","positions","columns","show_keys","trail_height","trail_fx","animation","graph","rhythm","rhythm_holds","reference_bpm","tablet","tosu","reaction_feed","practice_attempts","chart_clock","map_view","beatmap_artwork_mode","beatmap_artwork_full_theme","beatmap_artwork_palette","beatmap_artwork_backdrop","telemetry_provider"});
  return root;
}
// The property dialog owns its own selected UUID. Refresh uses that
// value, not the potentially older applied/render-thread settings.
struct HudPropertiesSelection { std::string link; };
bool refresh_hud_sources(obs_properties_t* props){
  auto* selection=static_cast<HudPropertiesSelection*>(obs_properties_get_param(props));
  auto* link=obs_properties_get(props,"hud_link");
  auto* status=obs_properties_get(props,"hud_status");
  if(!selection||!link||!status)return false;
  obs_property_list_clear(link);
  obs_property_list_add_string(link,"Select a Beatprint Overlay","");
  obs_enum_sources([](void* param,obs_source_t* source){
    const char* type=obs_source_get_id(source);
    if(type&&std::strcmp(type,"jkps.key-overlay")==0&&!obs_source_removed(source)){
      const char* id=obs_source_get_uuid(source);
      if(id&&*id)obs_property_list_add_string(static_cast<obs_property_t*>(param),obs_source_get_name(source),id);
    }
    return true;
  },link);
  const bool any=obs_property_list_item_count(link)>1;
  bool found=false;
  for(size_t i=1;i<obs_property_list_item_count(link);++i)
    if(selection->link==obs_property_list_item_string(link,i))found=true;
  std::string message;
  if(selection->link.empty()){
    message=any?"Choose an existing Beatprint Overlay as the Data source.":"Add a Beatprint Overlay from Sources → +, then Refresh data sources.";
  }else if(!found){
    obs_property_list_add_string(link,"Unavailable linked overlay",selection->link.c_str());
    message="The selected overlay is no longer available. Choose another Beatprint Overlay or restore the original.";
  }else{
    auto* parent=obs_get_source_by_uuid(selection->link.c_str());
    const bool showing=parent&&!obs_source_removed(parent)&&obs_source_showing(parent);
    if(parent)obs_source_release(parent);
    message=showing?"The selected overlay is visible. Panel data depends on the parent's enabled features.":"The selected overlay is not visible. Show its scene item; Data-only mode can keep its pixels hidden.";
  }
  obs_property_set_description(status,message.c_str());
  return true;
}
obs_properties_t* hud_props(void* data){
  auto* p=obs_properties_create();
  auto* selection=new HudPropertiesSelection;
  if(data){
    auto& o=*static_cast<Overlay*>(data);std::lock_guard lock(o.mutex);
    selection->link=o.hud_link;
  }
  obs_properties_set_param(p,selection,[](void* param){delete static_cast<HudPropertiesSelection*>(param);});
  auto* link=obs_properties_add_list(p,"hud_link","Data source",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  auto* status=obs_properties_add_text(p,"hud_status","",OBS_TEXT_INFO);
  obs_property_text_set_info_word_wrap(status,true);
  obs_properties_add_button2(p,"hud_refresh","Refresh data sources",[](obs_properties_t* props,obs_property_t*,void*){
    return refresh_hud_sources(props);
  },selection);
  obs_property_set_modified_callback(link,[](obs_properties_t* props,obs_property_t*,obs_data_t* settings){
    auto* selection=static_cast<HudPropertiesSelection*>(obs_properties_get_param(props));
    if(!selection)return false;
    selection->link=obs_data_get_string(settings,"hud_link");
    if(selection->link.size()>80)selection->link="invalid";
    return refresh_hud_sources(props);
  });
  refresh_hud_sources(p);
  auto* panel=obs_properties_add_list(p,"hud_panel","Panel",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  for(size_t i=0;i<std::size(hud_panels);++i)obs_property_list_add_string(panel,hud_labels[i],hud_panels[i]);
  auto* width=obs_properties_add_int_slider(p,"hud_width","Panel width",240,1600,4);
  obs_property_set_long_description(width,"Keys and trails inherit the parent grid dimensions; resize those in OBS using the scene transform.");
  obs_property_set_modified_callback(panel,[](obs_properties_t* props,obs_property_t*,obs_data_t* d){
    const std::string mode=obs_data_get_string(d,"hud_panel");
    const bool show=mode!="keys"&&mode!="trails"&&mode!="input";
    auto* w=obs_properties_get(props,"hud_width");
    if(obs_property_visible(w)==show)return false;
    obs_property_set_visible(w,show);return true;
  });
  auto* guide=obs_properties_add_text(p,"hud_guide","Keep the parent Overlay visible. Its Data-only mode hides its own pixels without stopping capture. Configure telemetry, artwork and tablet on the parent; all HUDs share its reset and history.",OBS_TEXT_INFO);
  obs_property_text_set_info_word_wrap(guide,true);
  return p;
}
obs_properties_t* companion_props(void* data){
  auto* root=obs_properties_create();auto* p=root;
  auto* link=obs_properties_add_list(p,"companion_link","Follow Beatprint Overlay",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(link,"Independent inputs","");
  obs_enum_sources([](void* param,obs_source_t* source){
    const char* type=obs_source_get_id(source);
    if(type&&std::strcmp(type,"jkps.key-overlay")==0){
      const char* id=obs_source_get_uuid(source);
      if(id&&*id)obs_property_list_add_string(static_cast<obs_property_t*>(param),obs_source_get_name(source),id);
    }return true;
  },link);
  obs_property_set_long_description(link,"Follow a visible regular Beatprint Overlay's layout, held inputs, timestamps and artwork accent; no separate input capture or telemetry in linked mode.");
  if(data){
    auto& o=*static_cast<Overlay*>(data);std::lock_guard lock(o.mutex);
    if(!o.cfg.companion_link.empty()){
      bool present=false;
      for(size_t i=0;i<obs_property_list_item_count(link);++i)
        if(o.cfg.companion_link==obs_property_list_item_string(link,i))present=true;
      if(!present)obs_property_list_add_string(link,"Unavailable linked overlay",o.cfg.companion_link.c_str());
    }
  }
  p=group(root,"independent_group","Independent inputs");
  obs_properties_add_bool(p,"preset_layout_only","Load layout only (preserve styling)");
  auto* preset=obs_properties_add_list(p,"preset","Load independent key layout",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(preset,"Custom / current","custom");
  obs_property_list_add_string(preset,"osu! standard","osu");
  obs_property_list_add_string(preset,"osu!taiko · Z X C V","taiko");
  obs_property_list_add_string(preset,"osu!taiko · D F J K","taiko_fj");
  obs_property_list_add_string(preset,"osu!catch · arrows + Shift","catch");
  obs_property_list_add_string(preset,"osu!catch · Z X + Shift","catch_zx");
  obs_property_list_add_string(preset,"osu!mania 4K","mania4");
  obs_property_list_add_string(preset,"osu!mania 7K","mania7");
  obs_property_list_add_string(preset,"osu!mania 6K","mania6");
  obs_property_list_add_string(preset,"osu!mania 9K","mania9");
  for(const auto& game:game_presets)obs_property_list_add_string(preset,game.name,game.id);
  obs_property_list_add_string(preset,"Numpad","numpad");
  obs_property_list_add_string(preset,"StepMania / DDR","dance");
  obs_property_list_add_string(preset,"WASD + mouse","wasd");
  obs_property_list_add_string(preset,"Controller buttons 0–7","pad");
  obs_property_list_add_string(preset,"Controller axes + buttons","pad_axis");
  obs_property_set_modified_callback(preset,preset_changed);
  obs_properties_add_button2(p,"visual_layout","Edit visual layout…",layout_button,data);
  obs_properties_add_text(p,"keys","Independent inputs",OBS_TEXT_DEFAULT);
  obs_properties_add_int(p,"columns","Automatic columns",1,16,1);
  obs_properties_add_text(p,"positions","Custom positions",OBS_TEXT_DEFAULT);
  obs_properties_add_text(p,"key_colors","Per-input colors",OBS_TEXT_DEFAULT);
  keyboard_properties(p);controller_properties(p,data);
  encoder_properties(p);
  obs_properties_add_int_slider(p,"pad_threshold","Controller axis threshold (%)",20,95,1);
  auto* warning=obs_properties_add_text(p,"input_warning","Check input configuration",OBS_TEXT_INFO);
  obs_property_text_set_info_type(warning,OBS_TEXT_INFO_WARNING);
  obs_property_text_set_info_word_wrap(warning,true);obs_property_set_visible(warning,false);
  auto* deck=obs_properties_add_list(p,"companion_deck","Independent controller style",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(deck,"Keyboard","keys");obs_property_list_add_string(deck,"Drum pads","drums");
  obs_property_list_add_string(deck,"Arcade deck","arcade");obs_property_list_add_string(deck,"Guitar deck","guitar");
  obs_properties_add_color(p,"active","Input accent");
  p=group(root,"aim_group","Pointer aiming");
  auto* hand=obs_properties_add_list(p,"companion_aim_hand","Aiming hand",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(hand,"Off (two tapping paws)","off");
  obs_property_list_add_string(hand,"Right paw","right");obs_property_list_add_string(hand,"Left paw","left");
  auto* aim_device=obs_properties_add_list(p,"companion_aim_device","Aiming input",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(aim_device,"Tablet pen","tablet");obs_property_list_add_string(aim_device,"X11 mouse cursor","mouse");
  obs_properties_add_path(p,"tablet_path","Independent pen device",OBS_PATH_FILE,"Input event devices (*)","/dev/input/");
  auto* guide=obs_properties_add_text(p,"aim_link_guide","Linked mode uses the parent Overlay's enabled tablet device. No additional capture is started.",OBS_TEXT_INFO);
  obs_property_text_set_info_word_wrap(guide,true);
  auto* mouse_link=obs_properties_add_text(p,"mouse_link_guide","Enable Share X11 cursor position on the parent Overlay. Linked sources never capture independently.",OBS_TEXT_INFO);
  obs_property_text_set_info_word_wrap(mouse_link,true);
  auto* mouse_guide=obs_properties_add_text(p,"mouse_aim_guide","X11 desktop cursor coordinates, sampled only while explicitly enabled. Crop to your play area. Native Wayland is unavailable; no device-pressure measurement.",OBS_TEXT_INFO);
  obs_property_text_set_info_word_wrap(mouse_guide,true);
  obs_properties_add_int_slider(p,"aim_x0","Crop left (%)",0,99,1);
  obs_properties_add_int_slider(p,"aim_x1","Crop right (%)",1,100,1);
  obs_properties_add_int_slider(p,"aim_y0","Crop top (%)",0,99,1);
  obs_properties_add_int_slider(p,"aim_y1","Crop bottom (%)",1,100,1);
  auto* rotation=obs_properties_add_list(p,"aim_rotation","Clockwise rotation",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_INT);
  for(int angle:{0,90,180,270})obs_property_list_add_int(rotation,std::to_string(angle).c_str(),angle);
  p=group(root,"performance_group","Performance animation");
  auto* appearance=obs_properties_add_list(p,"companion_appearance","Controller geometry",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(appearance,"Automatic (existing geometry)","auto");
  obs_property_list_add_string(appearance,"Grid (separate controls)","grid");
  obs_property_list_add_string(appearance,"Expanded instrument","expanded");
  obs_property_list_add_string(appearance,"Taiko drum (4 inputs)","taiko");
  obs_property_set_long_description(appearance,"Expanded enlarges knobs/platter on USC/IIDX presets. Taiko replaces the four drum pads with one split drum on the matching Taiko layout. Automatic keeps the existing pads. Custom layouts and aiming/finger rigs retain original geometry.");
  auto* finish=obs_properties_add_list(p,"companion_finish","Controller finish",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(finish,"Classic","classic");
  obs_property_list_add_string(finish,"Pearl","pearl");
  obs_property_list_add_string(finish,"Neon","neon");
  auto* analog=obs_properties_add_bool(p,"companion_analog","Show measured controller axis deflection");
  obs_property_set_long_description(analog,"Uses current calibrated joydev values from configured PadAxis bindings only. No encoder angle or velocity is inferred.");
  auto* relative=obs_properties_add_bool(p,"companion_relative","Show relative encoder motion");
  obs_property_set_long_description(relative,"Uses explicitly selected local EV_REL channels, or the linked parent's channels. Calibrate counts per revolution; this is relative travel, not absolute physical angle.");
  obs_properties_add_int(p,"encoder_counts_left","Left encoder counts per visual turn",1,65536,1);
  obs_properties_add_int(p,"encoder_counts_right","Right encoder counts per visual turn",1,65536,1);
  obs_properties_add_bool(p,"companion_fingers","Animate individual fingers");
  obs_properties_add_button2(p,"visual_fingers","Assign linked fingers visually…",layout_button,data);
  auto* fingers=obs_properties_add_text(p,"companion_finger_map","Finger assignments (lane order)",OBS_TEXT_DEFAULT);
  obs_property_set_long_description(fingers,"Comma-separated auto, L1–L4, R1–R4, in configured input order (linked mode: parent order). Empty/invalid entries use automatic assignment. An aiming hand is reserved; its assignments automatically move to the tapping hand. One finger per simultaneous target.");
  obs_properties_add_int_slider(p,"companion_expression","Playing expression strength (%)",0,100,5);
  obs_properties_add_bool(p,"companion_reactions","React to osu! telemetry");
  obs_properties_add_bool(p,"reaction_milestone","Celebrate combo milestones");
  obs_properties_add_int(p,"reaction_combo_step","Combo milestone interval",25,1000,25);
  obs_properties_add_bool(p,"reaction_miss","React to misses");
  obs_properties_add_bool(p,"reaction_slider","React to slider breaks");
  obs_properties_add_bool(p,"reaction_rest","Rest during reported breaks");
  obs_properties_add_bool(p,"reaction_results","React to results screen");
  obs_properties_add_int_slider(p,"reaction_duration","Transient reaction duration (%)",50,200,10);
  auto* reaction_guide=obs_properties_add_text(p,"reaction_link_guide","Enable telemetry or Share game reactions on the parent Overlay. No additional provider connection is opened.",OBS_TEXT_INFO);
  obs_property_text_set_info_word_wrap(reaction_guide,true);
  p=group(root,"character_group","Character");
  auto* character=obs_properties_add_list(p,"character_preset","Character",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  for(const auto& item:character_presets)obs_property_list_add_string(character,item.name,item.id);
  obs_property_list_add_string(character,"Seeded character creator","seeded");
  obs_property_list_add_string(character,"Workshop recipe","workshop");
  obs_properties_add_button2(p,"character_workshop","Open Character Workshop…",workshop_button,data);
  auto* recipe_warning=obs_properties_add_text(p,"recipe_warning","Workshop recipe missing or invalid. Open Workshop to create a valid recipe.",OBS_TEXT_INFO);
  obs_property_text_set_info_type(recipe_warning,OBS_TEXT_INFO_WARNING);obs_property_text_set_info_word_wrap(recipe_warning,true);
  obs_property_set_visible(recipe_warning,false);
  auto* seed=obs_properties_add_text(p,"character_seed","Character seed (name or number)",OBS_TEXT_DEFAULT);
  obs_property_set_long_description(seed,"Seeded creator: the same first 128 UTF-8 bytes reproduce the same v1 character. Try another name or number for a different mascot.");
  obs_properties_add_button2(p,"shuffle_seed","Shuffle character",seed_action,data);
  obs_properties_add_button2(p,"previous_seed","Previous / next character",seed_action,data);
  obs_properties_add_button2(p,"copy_seed","Copy seed",seed_action,data);
  auto* marking=obs_properties_add_list(p,"character_marking","Markings",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(marking,"Automatic / preset","auto");obs_property_list_add_string(marking,"None","none");
  obs_property_list_add_string(marking,"Blaze","blaze");obs_property_list_add_string(marking,"Spots","spots");obs_property_list_add_string(marking,"Stripes","stripes");
  auto* accessory=obs_properties_add_list(p,"character_accessory","Accessory",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(accessory,"Automatic / preset","auto");obs_property_list_add_string(accessory,"None","none");
  obs_property_list_add_string(accessory,"Bow","bow");obs_property_list_add_string(accessory,"Headphones","headphones");obs_property_list_add_string(accessory,"Antenna","antenna");
  obs_properties_add_bool(p,"character_override","Override preset coat and eye colors");
  obs_properties_add_color(p,"companion_coat","Coat color (classic or override)");
  obs_properties_add_color(p,"companion_eyes","Eye color (classic or override)");
  obs_properties_add_int_slider(p,"companion_scale","Render size (%)",50,200,25);
  obs_properties_add_bool(p,"companion_labels","Show key labels");
  obs_properties_add_bool(p,"companion_sleep","Sleep when idle");
  p=group(root,"companion_artwork_group","Independent telemetry and artwork");
  obs_properties_add_bool(p,"beatmap_artwork_palette","Use artwork accent (independent)");
  obs_properties_add_int_slider(p,"beatmap_artwork_strength","Artwork accent strength",0,100,5);
  auto* provider=obs_properties_add_list(p,"telemetry_provider","Telemetry provider",OBS_COMBO_TYPE_LIST,OBS_COMBO_FORMAT_STRING);
  obs_property_list_add_string(provider,"tosu","tosu");obs_property_list_add_string(provider,"StreamCompanion","sc");obs_property_list_add_string(provider,"AppBridge (custom rulesets)","appbridge");
  obs_properties_add_int(p,"tosu_port","tosu localhost port",1,65535,1);
  obs_properties_add_int(p,"sc_port","StreamCompanion localhost port",1,65535,1);
  wire_context(root,{"companion_link","companion_aim_hand","companion_aim_device","companion_fingers","companion_reactions","keys","positions","columns","character_preset","character_override","beatmap_artwork_palette","telemetry_provider"});
  return root;
}
// Called from the video tick, not the graphics callback. Prepare the
// actual painter with a detached current snapshot, never publish its
// pixels, and keep the normal synchronous path available until ready.
void prepare_raster(Overlay& o,jkps::Time now){
  if((!o.raster_worker&&!o.overlay_worker)||!o.visible||o.cfg.publish_only||o.async_faulted||
     !o.texture||o.force_sync||o.w<=0||o.h<=0||uint64_t(o.w)*o.h>4*1024*1024)return;
  const auto state=o.raster_worker?o.raster_worker->warmup_state():o.overlay_worker->warmup_state();
  if(state==RasterWarmup::Failed){o.async_faulted=true;return;}
  if(state!=RasterWarmup::Cold)return;
  bool submitted=false;
  try{
    if(o.raster_worker){
      auto job=companion_job(o);job.submitted_at=now;
      submitted=o.raster_worker->prepare(std::move(job));
    }else{
      RenderState snapshot=static_cast<const RenderState&>(o);
      snapshot.paint_time=now;snapshot.submitted_at=now;
      submitted=o.overlay_worker->prepare(std::move(snapshot));
    }
  }catch(...){}
  if(!submitted)o.async_faulted=true;
}
bool async_ready(Overlay& o,jkps::Time now){
  return (o.raster_worker||o.overlay_worker)&&o.visible&&!o.cfg.publish_only&&!o.force_sync&&!o.async_faulted&&
    o.texture&&o.tw==o.w&&o.th==o.h&&o.w>0&&o.h>0&&uint64_t(o.w)*o.h<=4*1024*1024&&o.pacer.async_allowed(now)&&
    (o.raster_worker?o.raster_worker->warmup_state():o.overlay_worker->warmup_state())==RasterWarmup::Ready;
}
// Both call sites hold the source mutex. The graphics callback remains
// the sole upload/acceptance owner; a tick can only submit detached work.
bool dispatch_raster(Overlay& o,jkps::Time now,bool from_tick){
  if(!o.dirty)return true;
  if(!o.pacer.can_submit(now,o.urgent)){
    if(o.profile&&!o.urgent&&o.pacer.deadline_defers(now))++o.profile->deadline_skips;
    return true;
  }
  bool submitted=false;
  try{
    const auto serial=o.pacer.submitted(now);
    if(o.raster_worker){
      auto job=companion_job(o);job.serial=serial;job.submitted_at=now;
      submitted=o.raster_worker->submit(std::move(job));
    }else{
      RenderState snapshot=static_cast<const RenderState&>(o);
      snapshot.paint_time=now;snapshot.serial=serial;snapshot.submitted_at=now;
      submitted=o.overlay_worker->submit(std::move(snapshot));
    }
  }catch(...){}
  if(!submitted){o.async_faulted=true;o.retire_raster();return false;}
  if(o.profile){
    if(o.urgent)++o.profile->urgent_requests;
    if(from_tick)++o.profile->tick_submissions;else ++o.profile->render_submissions;
  }
  o.dirty=false;o.urgent=false;o.last_draw=now;return true;
}
void finish_raster_tick(Overlay& o,jkps::Time now){
  prepare_raster(o,now);
  // Do not keep replacing frames for a source with no recent consumer.
  // On resumption the graphics path can reject stale output and recover.
  if(!o.render_dispatch_only&&o.last_render_callback>=0&&now-o.last_render_callback<=50&&
     o.dirty&&async_ready(o,now)&&!o.pacer.overdue(now))dispatch_raster(o,now,true);
}
void schedule_companion(Overlay& o,bool keys_active,const CompanionPointer& pointer,jkps::Time latest,jkps::Time now){
  const bool use_pointer=o.cfg.companion_aim.hand!=AimHand::Off;
  if(use_pointer)latest=std::max(latest,pointer.activity);
  const auto cadence=companion_cadence(keys_active,use_pointer&&pointer.ready&&pointer.present,
    o.game_reaction,now,std::max(latest,o.companion_since),o.cfg.companion_sleep);
  if(o.companion_schedule.transition(cadence))o.urgent=true;
  if(o.companion_schedule.request(cadence,now,o.last_draw))o.dirty=true;
}
void tick(void* data,float){
  auto& o=*static_cast<Overlay*>(data);std::lock_guard lock(o.mutex);
  if(o.hud){hud_tick(o);return;}
  jkps::Time now=clock_ms();bool showing=obs_source_showing(o.source);
  if(!showing){
    if(o.visible){o.unregister_feed();o.linked_feed.reset();o.linked_state={};o.linked_live=false;o.tosu_poller.configure(false,o.cfg.telemetry_port(),o.cfg.telemetry_provider,o.cfg.needs_map_timing());o.telemetry.reset();o.clock_bridge.reset();o.chart_view.reset();o.practice.observe({},now);o.practice_seen.reset();o.practice.gap();o.practice_view=o.practice.view();o.telemetry_health={};o.health_sample_at=-1;o.reactions.reset();o.game_reaction={};o.clear_beatmap_art();o.visible=false;o.configure_capture();o.retire_raster();}
    return;
  }
  if(!o.visible){o.visible=true;o.companion_since=now;o.register_feed();o.configure_capture();o.tosu_poller.configure(o.cfg.needs_telemetry(),o.cfg.telemetry_port(),o.cfg.telemetry_provider,o.cfg.needs_map_timing());}
  if(o.companion&&!o.cfg.companion_link.empty()){
    o.linked_feed=lookup_feed(o.cfg.companion_link);
    const bool previously_live=o.linked_live;
    const bool mouse=o.cfg.companion_aim.device==AimDevice::Mouse;
    bool visual_changed=false;
    o.linked_live=false;
    if(o.linked_feed){
      std::lock_guard lock(o.linked_feed->mutex);
      if(o.linked_feed->live){
        visual_changed=companion_feed_changed(o.linked_state,o.linked_feed->state,o.cfg.companion_aim,o.cfg.companion_analog,o.cfg.companion_relative);
        o.linked_state=o.linked_feed->state;o.linked_live=true;
      }
    }
    if(!o.linked_live)o.linked_state={};
    update_reaction(o,o.linked_state.game,now);
    if(previously_live!=o.linked_live)o.retire_raster();
    o.model.advance(now,o.cfg.duration);
    const auto& pointer=mouse?o.linked_state.mouse:o.linked_state.pointer;
    auto latest=o.linked_state.last_activity;bool active=false;
    for(const auto& lane:o.linked_state.lanes){
      latest=std::max(latest,lane.pressed);
      active|=lane.down||(lane.pressed>=0&&now-lane.pressed<240);
    }
    if(o.cfg.companion_relative)for(const auto& motion:o.linked_state.relative)if(motion.valid){
      latest=std::max(latest,motion.at);active|=relative_recent(motion,now);
    }
    if(previously_live!=o.linked_live||visual_changed){o.dirty=true;o.urgent=true;}
    schedule_companion(o,active,pointer,latest,now);
    finish_raster_tick(o,now);return;
  }
  TelemetryReceipt chart_receipt;bool chart_refresh=false;
  if(o.cfg.needs_telemetry()){
    if(o.cfg.chart_clock)chart_receipt=o.tosu_poller.receipt();
    auto next=o.cfg.chart_clock?chart_receipt.snapshot:o.tosu_poller.shared_snapshot();
    if(next!=o.telemetry){
      chart_refresh=true;
      if((!o.companion||o.cfg.needs_art())&&
         (bool(next)!=bool(o.telemetry)||(next&&o.telemetry&&(next->art_key!=o.telemetry->art_key||next->continuity!=o.telemetry->continuity))))o.retire_raster();
      o.telemetry=std::move(next);
      // Companion telemetry has no visible projection except the reaction
      // tracker and the separately invalidated artwork snapshot.
      if(!o.companion){o.dirty=true;o.urgent=true;o.hud_changed=true;}
    }
  }
  // Health diagnostics are sampled only while a connection HUD is linked.
  // They do not force the parent's main texture to repaint.
  if(o.cfg.needs_telemetry()&&o.feed&&(o.health_sample_at<0||now-o.health_sample_at>=500)){
    bool readers=false;{std::lock_guard lock(o.feed->mutex);readers=o.feed->health_readers>0;}
    if(readers){
      auto health=o.tosu_poller.health();o.health_sample_at=now;
      if(health!=o.telemetry_health){o.telemetry_health=health;o.hud_changed=true;}
    }
  }
  if(o.cfg.needs_art()){
    ArtRequest request{o.cfg.telemetry_provider,o.cfg.telemetry_port(),o.telemetry?o.telemetry->art_key:std::string{},o.telemetry?o.telemetry->continuity:0};
    if(request!=o.art_request){
      o.art_request=std::move(request);o.art_worker.configure(o.art_request);
      o.beatmap_art.reset();o.art_started=-1;o.retire_raster();o.hud_changed=true;
    }
    auto art=o.art_worker.snapshot();
    if(art!=o.beatmap_art){o.beatmap_art=std::move(art);o.art_started=now;o.dirty=true;o.urgent=true;o.hud_changed=true;}
    if(o.beatmap_art&&o.last_draw<o.art_started+400&&now-o.last_draw>=33)o.dirty=true;
  }
  // Publish only the six already-extracted colors, even without HUD readers.
  // Existing artwork demand and download lifecycle remain unchanged.
  if(o.feed){
    synapse_artwork_palette_v1 palette{};
    if(obs_source_enabled(o.source)&&o.cfg.needs_art()&&o.beatmap_art){
      const auto& a=*o.beatmap_art;
      palette={1,sizeof(palette),os_gettime_ns(),{a.accent,a.theme.surface,a.theme.secondary,a.theme.accent,a.theme.highlight,a.theme.text}};
    }
    std::unique_lock lock(o.feed->mutex,std::try_to_lock);
    if(lock)o.feed->palette=palette;
  }
  const auto before=o.model.total;const auto before_kps=o.model.kps();
  bool trail_enabled=o.cfg.show_keys&&o.cfg.trail>0&&o.cfg.trail_fx!="off"&&o.cfg.trail_strength>0;
  auto moving_trails=[&]{
    return trail_enabled&&std::any_of(o.model.keys.begin(),o.model.keys.end(),[&](auto& k){
      return std::any_of(k.trails.begin(),k.trails.end(),[&](auto& trail){
        return trail_redraw_needed(trail,o.drawn_model_time,o.cfg.duration,o.cfg.trail_fx);
      });
    });
  };
  bool was_animated=moving_trails();
  auto events=o.capture.take();
  auto status=o.capture.status();status.pending=0;
  if(status.lost>o.capture_status.lost)
    blog(LOG_WARNING,"[jkps-overlay] input backlog lost %llu queued edges; held state recovered",
         static_cast<unsigned long long>(status.lost-o.capture_status.lost));
  if(status.tablet!=o.capture_status.tablet||status.tablet_ready!=o.capture_status.tablet_ready){
    if(status.tablet.present||o.capture_status.tablet.present)o.tablet_activity=now;
  }
  const bool show_mouse=o.companion&&o.cfg.companion_aim.hand!=AimHand::Off&&o.cfg.companion_aim.device==AimDevice::Mouse;
  if(capture_visual_changed(o.capture_status,status,show_mouse,o.companion&&o.cfg.companion_analog,o.companion&&o.cfg.companion_relative)){o.dirty=true;o.urgent=true;o.hud_changed=true;}
  if(!o.companion&&(events.resync||events.lost||status.lost>o.capture_status.lost||
      (o.capture_status.keyboard_ready&&!status.keyboard_ready)||
      (o.capture_status.pad_ready&&!status.pad_ready)||
      (o.capture_status.keyboard_session&&o.capture_status.keyboard_session!=status.keyboard_session)||
      (o.capture_status.pad_session&&o.capture_status.pad_session!=status.pad_session))){
    o.practice.gap();if(o.cfg.chart_clock){o.clock_bridge.capture_gap(now);chart_refresh=true;}
  }
  o.capture_status=status;
  // Drain the captured batch into the previous observed attempt first.
  // The provider observation is not an exact game-start timestamp.
  apply_capture(o.model,events,o.reset_boundary,[&](size_t lane,jkps::Time at,bool seed){
    if(!o.companion){if(seed){o.practice.gap();if(o.cfg.chart_clock){o.clock_bridge.capture_gap(at);chart_refresh=true;}}else o.practice.press(lane,at);}
  });
  now=clock_ms();
  bool changed=!events.events.empty();if(changed)o.urgent=true;o.model.advance(now,o.cfg.duration);
  if(o.companion){
    update_reaction(o,reaction_sample(o.telemetry),now);
    auto latest=o.model.last_hold_edge;bool active=false;
    for(const auto& key:o.model.keys){
      latest=std::max(latest,key.pressed_at);
      active|=key.down||(key.pressed_at>=0&&now-key.pressed_at<240);
    }
    if(o.cfg.companion_relative)for(const auto& motion:o.capture_status.relative)if(motion.valid){
      latest=std::max(latest,motion.at);active|=relative_recent(motion,now);
    }
    const auto& tablet=o.capture_status.tablet;
    const CompanionPointer pen{o.capture_status.tablet_ready,tablet.present,tablet.touch,tablet.x,tablet.y,tablet.pressure,o.tablet_activity};
    const auto& pointer=o.cfg.companion_aim.device==AimDevice::Mouse?o.capture_status.mouse:pen;
    if(changed)o.dirty=true;
    schedule_companion(o,active,pointer,latest,now);
    finish_raster_tick(o,now);return;
  }
  if(o.cfg.practice_attempts&&o.practice_seen!=o.telemetry){
    o.practice_seen=o.telemetry;
    PracticeObservation observation;
    if(auto t=o.telemetry)observation={t->context.activity,t->art_key,t->mods,t->context.mode,t->continuity,t->map_time_ms};
    o.practice.observe(observation,now);
  }
  auto practice=o.practice.view();
  if(practice!=o.practice_view){o.practice_view=practice;o.hud_changed=true;}
  if(o.cfg.chart_clock&&(chart_refresh||changed||!o.chart_view||
     chart_receipt.map_received_ms!=o.chart_seen_at||chart_receipt.clock_epoch!=o.chart_seen_epoch||
     (o.chart_view->state!=ChartClockState::Waiting&&chart_receipt.map_received_ms>=0&&now-chart_receipt.map_received_ms>500))){
    o.chart_seen_at=chart_receipt.map_received_ms;o.chart_seen_epoch=chart_receipt.clock_epoch;
    auto view=o.clock_bridge.view(chart_receipt,now,true,o.cfg.chart_age_ms,o.cfg.subdivision,
      o.model.rhythm,o.model.keys.size(),o.cfg.analytics_policy);
    if(!o.chart_view||view!=*o.chart_view){
      const bool retired_grid=o.chart_view&&o.chart_view->tick_count&&!view.tick_count;
      o.chart_view=std::make_shared<const ChartClockView>(std::move(view));o.hud_changed=true;
      if(o.cfg.rhythm&&!o.cfg.rhythm_holds){
        o.dirty=true;
        if(retired_grid)o.retire_raster(); // never consume a pre-gap chart grid
      }
    }
  }
  if(changed)o.hud_changed=true;
  publish_feed(o,now);
  // Release transitions also need a repaint even when the total is unchanged.
  bool animation=moving_trails();
  bool fading=o.cfg.show_keys && o.cfg.release_ms>0 && std::any_of(o.model.keys.begin(),o.model.keys.end(),[&](auto& k){
    return !k.down && k.released_at>=0 && o.drawn_model_time<k.released_at+o.cfg.release_ms;
  });
  bool graph_moving=o.cfg.graph && o.model.last_press>=0 && o.last_draw/100!=now/100 &&
    o.last_draw<=o.model.last_press+o.cfg.graph_seconds*1000+1100;
  bool rhythm_moving=o.cfg.rhythm && now-o.last_draw>=33 &&
    (o.cfg.rhythm_holds?
      (std::any_of(o.model.keys.begin(),o.model.keys.end(),[](auto& k){return k.down;})||
       (o.model.last_hold_edge>=0&&o.last_draw<=o.model.last_hold_edge+o.cfg.rhythm_seconds*1000+100)):
      (o.model.rhythm.last>=0&&(o.last_draw<=o.model.rhythm.last+o.cfg.rhythm_seconds*1000+100 ||
       ((o.cfg.reference_bpm>0||o.cfg.chart_clock) && o.model.rhythm.anchor>=0))));
  bool key_motion=o.cfg.show_keys && o.cfg.animation_strength>0 && o.cfg.animation!="none" &&
    std::any_of(o.model.keys.begin(),o.model.keys.end(),[&](const auto& k){
      auto edge=press_pulse_animation(o.cfg.animation)?k.pressed_at:std::max(k.pressed_at,k.released_at);
      return edge>=0 && o.drawn_model_time<edge+o.cfg.animation_ms;
    });
  if(changed || before!=o.model.total || before_kps!=o.model.kps() || fading || graph_moving || rhythm_moving || key_motion ||
     (trail_enabled && (was_animated || animation)) ||
     (o.cfg.stats && o.model.total && now-o.last_draw>=100 &&
       static_cast<int64_t>(o.model.average()*10+.5)!=o.drawn_average))o.dirty=true;
  finish_raster_tick(o,now);
}
uint32_t width(void* data){auto& o=*static_cast<Overlay*>(data);std::lock_guard lock(o.mutex);return o.w;}
uint32_t height(void* data){auto& o=*static_cast<Overlay*>(data);std::lock_guard lock(o.mutex);return o.h;}
void render(void* data,gs_effect_t*){
  auto& o=*static_cast<Overlay*>(data);
  using Clock=std::chrono::steady_clock;
  const auto started=o.profile?Clock::now():Clock::time_point{};
  std::lock_guard lock(o.mutex);
  if(o.cfg.publish_only){
    if(o.texture){gs_texture_destroy(o.texture);o.texture=nullptr;o.tw=o.th=0;}
    if(o.surface){if(o.profile)o.profile->account(o.surface);cairo_surface_destroy(o.surface);o.surface=nullptr;}
    return;
  }
  if(!o.texture || o.tw!=o.w || o.th!=o.h){
    if(o.profile)++o.profile->texture_allocations;
    if(o.texture)gs_texture_destroy(o.texture);
    o.texture=gs_texture_create(o.w,o.h,GS_BGRA,1,nullptr,GS_DYNAMIC);
    o.tw=o.w;o.th=o.h;o.retire_raster();
  }
  if(!o.texture)return;
  bool uploaded_worker=false;
  const auto now=clock_ms();o.last_render_callback=now;o.pacer.observe_render(now);
  if(o.profile&&o.pacer.deadline_ready(now))++o.profile->deadline_ready;
  bool async_mode=async_ready(o,now);
  auto fallback=[&]{
    o.retire_raster();o.pacer.fallback(now);async_mode=false;
  };
  if(async_mode){
    if(auto ready=o.raster_worker?o.raster_worker->take():o.overlay_worker->take()){
      if(ready->failed||ready->width!=o.w||ready->height!=o.h){
        o.async_faulted=true;o.retire_raster();async_mode=false;
        blog(LOG_WARNING,"[jkps-overlay] asynchronous raster failed; using synchronous renderer");
      }else if(!o.pacer.accept(ready->serial,ready->submitted_at,now,ready->paint_us,ready->ready_at)){
        if(o.profile)++o.profile->stale_frames;
        fallback();
      }else{
        const auto start=o.profile?Clock::now():Clock::time_point{};
        gs_texture_set_image(o.texture,ready->pixels.data(),ready->stride,false);
        uploaded_worker=true;
        o.drawn_model_time=ready->model_time;
        o.drawn_average=ready->drawn_average;
        if(o.profile){
          o.profile->upload.add(std::chrono::duration<double,std::micro>(Clock::now()-start).count());
          o.profile->worker_paint.add(ready->paint_us);
          o.profile->frame_age.add(1000.*(now-ready->submitted_at));
          if(ready->ready_at>=ready->submitted_at&&ready->ready_at<=now){
            o.profile->worker_service.add(1000.*(ready->ready_at-ready->submitted_at));
            o.profile->ready_age.add(1000.*(now-ready->ready_at));
          }
          if(ready->model_time>0&&now>=ready->model_time)o.profile->model_age.add(1000.*(now-ready->model_time));
          ++o.profile->worker_frames;++o.profile->redraws;
          o.profile->deck_hits+=ready->deck_hits;o.profile->deck_builds+=ready->deck_builds;
        }
        // gs_texture_set_image consumes the CPU bytes before returning.
        // Recycle only now, after the render thread no longer reads them.
        if(o.raster_worker)o.raster_worker->recycle(std::move(*ready));
        else o.overlay_worker->recycle(std::move(*ready));
      }
    }
    if(async_mode&&o.pacer.overdue(now)){
      if(o.profile)++o.profile->watchdog_fallbacks;
      fallback();
    }
    if(async_mode&&o.dirty&&o.pacer.can_submit(now,o.urgent)){
      if(!dispatch_raster(o,now,false))async_mode=false;
    }else if(async_mode&&o.dirty&&o.profile){
      ++o.profile->paced_frames;
      if(!o.urgent&&o.pacer.deadline_defers(now))++o.profile->deadline_skips;
    }
  }
  if(o.dirty&&!async_mode){
    const auto paint_started=o.profile?Clock::now():Clock::time_point{};
    if(!paint(o))return;
    const auto upload_started=o.profile?Clock::now():Clock::time_point{};
    gs_texture_set_image(o.texture,cairo_image_surface_get_data(o.surface),cairo_image_surface_get_stride(o.surface),false);
    if(o.profile){
      const auto uploaded=Clock::now();
      o.profile->paint.add(std::chrono::duration<double,std::micro>(upload_started-paint_started).count());
      o.profile->upload.add(std::chrono::duration<double,std::micro>(uploaded-upload_started).count());
      ++o.profile->redraws;
    }
    o.force_sync=false;o.dirty=false;o.urgent=false;o.last_draw=clock_ms();o.drawn_model_time=o.model_view().now;o.drawn_average=static_cast<int64_t>(o.model_view().average()*10+.5);
  }else if(o.profile&&!uploaded_worker)++o.profile->reused;
  auto* effect=obs_get_base_effect(OBS_EFFECT_DEFAULT);
  gs_effect_set_texture(gs_effect_get_param_by_name(effect,"image"),o.texture);
  gs_blend_state_push();gs_blend_function(GS_BLEND_ONE,GS_BLEND_INVSRCALPHA);
  while(gs_effect_loop(effect,"Draw"))gs_draw_sprite(o.texture,0,o.w,o.h);
  gs_blend_state_pop();
  if(o.profile)o.profile->callback.add(std::chrono::duration<double,std::micro>(Clock::now()-started).count());
}
const char* name(void*){return "Beatprint Overlay";}
const char* companion_name(void*){return "Beatprint Companion";}
const char* hud_name(void*){return "Beatprint Linked HUD";}
}
// Optional same-process observation. Registry and feed locks are try-only;
// callers own the output and never receive a pointer into the provider.
extern "C" MODULE_EXPORT bool jkps_artwork_palette_v1(const char* uuid,synapse_artwork_palette_v1* out,uint32_t size){
  if(!out||size!=sizeof(*out)||!uuid||strnlen(uuid,37)!=36)return false;
  *out={};
  try {
  std::shared_ptr<CompanionFeed> feed;
  {
    std::unique_lock lock(feed_registry_mutex,std::try_to_lock);
    if(!lock)return false;
    auto i=feed_registry.find(uuid);
    if(i!=feed_registry.end())feed=i->second.lock();
  }
  if(!feed)return false;
  std::unique_lock lock(feed->mutex,std::try_to_lock);
  if(!lock||!synapse_artwork_palette_valid(&feed->palette,os_gettime_ns()))return false;
  *out=feed->palette;return true;
  }catch(...){return false;}
}
bool obs_module_load(void){
  static obs_source_info info{};
  info.id="jkps.key-overlay";info.type=OBS_SOURCE_TYPE_INPUT;
  info.output_flags=OBS_SOURCE_VIDEO|OBS_SOURCE_CUSTOM_DRAW;
  info.get_name=name;info.create=create;info.destroy=destroy;info.update=update;
  info.get_defaults=defaults;info.get_properties=props;info.get_width=width;info.get_height=height;
  info.video_tick=tick;info.video_render=render;
  obs_register_source(&info);
  static obs_source_info companion_info{};
  companion_info=info;companion_info.id="jkps.companion";companion_info.get_name=companion_name;
  companion_info.create=create_companion;companion_info.get_defaults=companion_defaults;
  companion_info.get_properties=companion_props;
  obs_register_source(&companion_info);
  static obs_source_info hud_info{};
  hud_info=info;hud_info.id="jkps.linked-hud";hud_info.get_name=hud_name;
  hud_info.create=create_hud;hud_info.update=hud_update;hud_info.get_defaults=hud_defaults;hud_info.get_properties=hud_props;
  obs_register_source(&hud_info);return true;
}

void obs_module_post_load(void){jkps::director_start();}
void obs_module_unload(void){jkps::director_stop();jkps::shutdown_capture_hub();}
