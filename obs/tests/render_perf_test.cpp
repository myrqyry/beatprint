#include "draw_helpers.hpp"
#include "raster_surface.hpp"
#include "companion_renderer.hpp"
#include "render_profile.hpp"
#include <chrono>
#include <cstdlib>
#include <thread>
#include <barrier>
#include <array>
#include <exception>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
using Clock=std::chrono::steady_clock;
void draw(cairo_t* c,int i){
  cairo_set_operator(c,CAIRO_OPERATOR_SOURCE);rgba(c,0);cairo_paint(c);cairo_set_operator(c,CAIRO_OPERATOR_OVER);
  for(int j=0;j<16;++j){
    text(c,"K"+std::to_string(j+1),j%4*90,j/4*60,88,22,0xfff4f4f4,true,"Sans",0xc0402020);
    text(c,std::to_string((i/8+j)%80),j%4*90,j/4*60+28,88,14,0xffe0c080,false,"Sans");
  }
  text(c,"KPS · PEAK · AVERAGE",0,250,360,14,0xffe0e0e0,true,"Sans");
  text(c,"日本語 café — rhythm",0,280,360,12,0xffdddddd,false,"Sans");
  // Transformed text must retain exactly the old layout behavior.
  cairo_save(c);cairo_translate(c,45,310);cairo_rotate(c,.05);cairo_scale(c,1.12,.92);
  text(c,"motion",0,0,150,18,0xffeeeeee,true,"Sans",0xaa202020);cairo_restore(c);
}
void variant(cairo_t* c,int i){
  cairo_set_operator(c,CAIRO_OPERATOR_SOURCE);rgba(c,0);cairo_paint(c);cairo_set_operator(c,CAIRO_OPERATOR_OVER);
  cairo_scale(c,1.25,1.25);
  auto* options=cairo_font_options_create();
  cairo_font_options_set_antialias(options,i%2?CAIRO_ANTIALIAS_NONE:CAIRO_ANTIALIAS_GRAY);
  cairo_set_font_options(c,options);cairo_font_options_destroy(options);
  text(c,"Long label that must be ellipsized",2,4,100,15,0xfffefefe,true,i%2?"Serif":"Sans",0xaa112233);
  text(c,"Long label that must be ellipsized",2,40,160,15,0xfffefefe,false,"Sans");
}
int main(){
  auto* base=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,400,360);
  auto* cached=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,400,360);
  check(enable_text_cache(cached),"cache attaches to surface");
  auto frame=[](cairo_surface_t* s,int i,bool variants=false){
    auto* c=cairo_create(s);if(variants)variant(c,i);else draw(c,i);cairo_destroy(c);cairo_surface_flush(s);
  };
  auto parity=[&]{check(!std::memcmp(cairo_image_surface_get_data(base),cairo_image_surface_get_data(cached),400*360*4),"cached and reference pixels match exactly");};
  for(int i=0;i<35;++i){frame(base,i);frame(cached,i);parity();}
  for(int i=0;i<4;++i){frame(base,i,true);frame(cached,i,true);parity();}
  auto stats=text_cache_stats(cached);
  check(stats.hits>500&&stats.entries<=128,"cache actually reused layouts; bounded entries");
  auto* c=cairo_create(cached);for(int i=0;i<500;++i)text(c,std::to_string(i)+" unique",0,0,250,12,0xffffffff);cairo_destroy(c);
  check(text_cache_stats(cached).entries<=128,"dynamic text cannot grow cache");
  // LRU survival, eviction, and a complete environment change.
  {
    TextCache bounded;
    auto* ctx=cairo_create(cached);
    std::vector<std::string> keys;
    for(int i=0;i<128;++i)keys.push_back("a fairly long distinct label "+std::to_string(i));
    auto lookup=[&](int i){return bounded.get(ctx,keys[size_t(i)],200,14,false,"Sans");};
    for(int i=0;i<128;++i)lookup(i);
    auto before=bounded.stats();
    lookup(0);
    bounded.get(ctx,"another key",200,14,false,"Sans");
    lookup(0);
    check(bounded.stats().hits==before.hits+2&&bounded.stats().entries==128,"LRU refreshed entry survives");
    auto misses=bounded.stats().misses;lookup(1);
    check(bounded.stats().misses==misses+1,"least recent entry evicted");
    // Temporary caller strings may be reused or mutated immediately.
    std::string scratch="ephemeral label with heap storage";
    bounded.get(ctx,scratch,200,14,false,"Sans");scratch.assign(200,'x');
    auto hits=bounded.stats().hits;
    bounded.get(ctx,"ephemeral label with heap storage",200,14,false,"Sans");
    check(bounded.stats().hits==hits+1,"index owns stable key backing");
    misses=bounded.stats().misses;
    bounded.get(ctx,"ephemeral label with heap storage",201,14,false,"Sans");
    bounded.get(ctx,"ephemeral label with heap storage",200,15,false,"Sans");
    bounded.get(ctx,"ephemeral label with heap storage",200,14,true,"Sans");
    bounded.get(ctx,"ephemeral label with heap storage",200,14,false,"Serif");
    check(bounded.stats().misses==misses+4,"all layout key fields distinct");
    for(int i=0;i<1024;++i){
      auto label="replacement label "+std::to_string(i);
      bounded.get(ctx,label,200,14,false,"Sans");
      hits=bounded.stats().hits;
      bounded.get(ctx,label,200,14,false,"Sans");
      check(bounded.stats().hits==hits+1&&bounded.stats().entries==128,"repeated eviction and relookup");
    }
    cairo_scale(ctx,1.25,1.25);lookup(0);
    check(bounded.stats().entries==1,"environment invalidates all entries");
    cairo_destroy(ctx);
  }
  if(std::getenv("JKPS_BENCH_TEXT_LOOKUP")){
    auto* ctx=cairo_create(cached);
    for(int n:{4,16,64,128}){
      TextCache cache;std::vector<std::string> keys;
      for(int i=0;i<n;++i)keys.push_back("a fairly long distinct label "+std::to_string(i));
      for(auto& key:keys)cache.get(ctx,key,200,14,false,"Sans");
      RenderSamples batches;
      for(int b=0;b<100;++b){
        auto start=Clock::now();
        for(int i=0;i<4096;++i)cache.get(ctx,keys[size_t((i*37+b)%n)],200,14,false,"Sans");
        batches.add(std::chrono::duration<double,std::nano>(Clock::now()-start).count()/4096);
      }
      std::cout<<"LOOKUP_BENCH entries="<<n<<" p50_ns="<<batches.summary().p50<<" p95_ns="<<batches.summary().p95
        <<" hits="<<cache.stats().hits<<std::endl;
    }
    cairo_destroy(ctx);
  }
  // Each surface borrows the output bytes and a painter-owned cache.
  RasterSurface painter;
  std::vector<uint8_t> pixels;
  int stride=0;
  for(int i=0;i<4;++i){
    auto surface=painter.create(pixels,400,360,stride,true);
    check(surface&&stride==1600&&cairo_image_surface_get_data(surface.get())==pixels.data(),"Cairo writes into frame allocation");
    frame(base,i);frame(surface.get(),i);
    check(pixels.size()==400*360*4&&!std::memcmp(pixels.data(),cairo_image_surface_get_data(base),pixels.size()),"direct output pixel parity");
    if(i)check(text_cache_stats(surface.get()).hits>0,"cache survives surface retirement");
  }
  auto uncached=painter.create(pixels,200,100,stride,false);
  check(uncached&&stride==800&&pixels.size()==80000&&!surface_text_cache(uncached.get()),"resize and disable cache");
  uncached.reset();
  check(!painter.create(pixels,0,100,stride,true),"invalid dimensions rejected");
  // Pango's default maps must be distinct while all painters are alive.
  // Exercise cached, uncached and transformed text on each thread.
  std::array<PangoFontMap*,3> maps{};
  std::array<std::exception_ptr,2> errors{};
  std::barrier ready(3);
  maps[0]=pango_cairo_font_map_get_default();
  std::array<std::thread,2> workers;
  for(size_t n=0;n<workers.size();++n)workers[n]=std::thread([&,n]{
    maps[n+1]=pango_cairo_font_map_get_default();
    ready.arrive_and_wait();
    try{
      RasterSurface local;
      std::vector<uint8_t> bytes;
      int row=0;
      RasterSurface::Surface ref(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,400,360));
      for(int i=0;i<40;++i){
        auto target=local.create(bytes,400,360,row,true);
        check(bool(target),"concurrent raster surface");
        frame(ref.get(),i);frame(target.get(),i);
        check(!std::memcmp(bytes.data(),cairo_image_surface_get_data(ref.get()),bytes.size()),"concurrent worker pixel parity");
      }
    }catch(...){errors[n]=std::current_exception();}
    ready.arrive_and_wait();
  });
  ready.arrive_and_wait();
  const bool distinct=maps[0]&&maps[1]&&maps[2]&&maps[0]!=maps[1]&&maps[0]!=maps[2]&&maps[1]!=maps[2];
  for(int i=0;i<40;++i){frame(base,i);frame(cached,i);}
  ready.arrive_and_wait();
  for(auto& worker:workers)worker.join();
  check(distinct,"Pango default maps are thread-local");
  for(auto error:errors)if(error)std::rethrow_exception(error);
  parity();
  // Interleaved samples limit the effect of CPU load changes.
  RenderSamples cold,hot;
  for(int i=0;i<400;++i){
    auto sample=[&](cairo_surface_t* s,RenderSamples& out){auto start=Clock::now();frame(s,i);out.add(std::chrono::duration<double,std::micro>(Clock::now()-start).count());};
    if(i%2){sample(cached,hot);sample(base,cold);}else{sample(base,cold);sample(cached,hot);}
  }
  auto a=cold.summary(),b=hot.summary();
  std::cout<<"16-lane CPU raster benchmark (microseconds): uncached p50="<<a.p50<<" p95="<<a.p95<<" p99="<<a.p99
           <<" cached p50="<<b.p50<<" p95="<<b.p95<<" p99="<<b.p99<<"\n";
  RenderSamples samples;for(int i=1;i<=100;++i)samples.add(i);
  auto result=samples.summary();check(result.count==100&&result.p50==50&&result.p95==95&&result.p99==99,"nearest-rank timing quantiles");
  for(int i=0;i<3000;++i)samples.add(3);
  result=samples.summary();check(result.count==3100&&result.retained==2048&&result.p99==3,"bounded profiling samples");
  cairo_surface_destroy(base);cairo_surface_destroy(cached);
  std::cout<<"render cache pixel parity, bounds and profile quantiles PASS\n";
}
