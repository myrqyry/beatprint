#pragma once
#include <pango/pangocairo.h>
#include <list>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <cstdint>
namespace jkps {
inline PangoLayout* make_text_layout(cairo_t* c,const std::string& s,int width,int px,bool bold,const std::string& family){
  auto* layout=pango_cairo_create_layout(c);
  auto* font=pango_font_description_new();
  pango_font_description_set_family(font,family.c_str());
  pango_font_description_set_absolute_size(font,px*PANGO_SCALE);
  pango_font_description_set_weight(font,bold?PANGO_WEIGHT_BOLD:PANGO_WEIGHT_NORMAL);
  pango_layout_set_font_description(layout,font);
  pango_font_description_free(font);
  pango_layout_set_text(layout,s.c_str(),-1);
  pango_layout_set_width(layout,width*PANGO_SCALE);
  pango_layout_set_ellipsize(layout,PANGO_ELLIPSIZE_END);
  pango_layout_set_alignment(layout,PANGO_ALIGN_CENTER);
  pango_layout_set_single_paragraph_mode(layout,TRUE);
  return layout;
}
struct TextCacheStats {uint64_t hits=0,misses=0,bypassed=0;size_t entries=0;};
struct LayoutUnref {void operator()(PangoLayout* l)const{if(l)g_object_unref(l);}};
using OwnedLayout=std::unique_ptr<PangoLayout,LayoutUnref>;
struct LayoutLease {PangoLayout* layout;OwnedLayout owned;};
class TextCache {
  struct KeyView {
    std::string_view value,family;
    int width,px;bool bold;
    bool operator==(const KeyView&)const=default;
  };
  struct Key {
    std::string value,family;
    int width,px;bool bold;
    KeyView view()const{return {value,family,width,px,bold};}
  };
  struct KeyHash {
    size_t operator()(KeyView k)const noexcept{
      size_t h=std::hash<std::string_view>{}(k.value);
      auto mix=[&](size_t v){h^=v+size_t(0x9e3779b9u)+(h<<6)+(h>>2);};
      mix(std::hash<std::string_view>{}(k.family));
      mix(static_cast<size_t>(k.width));mix(static_cast<size_t>(k.px));mix(k.bold);
      return h;
    }
  };
  struct Entry {Key key;OwnedLayout layout;};
  std::list<Entry> lru;
  // Views refer exclusively to immutable strings in stable list nodes.
  // Remove index entries before erasing their owning nodes.
  std::unordered_map<KeyView,std::list<Entry>::iterator,KeyHash> index;
  void clear(){index.clear();lru.clear();}
  cairo_font_options_t* previous=cairo_font_options_create();
  cairo_font_options_t* current=cairo_font_options_create();
  double scale_x=0,scale_y=0,device_x=0,device_y=0,offset_x=0,offset_y=0;
  unsigned font_serial=0;
  PangoFontMap* font_map=nullptr;
  TextCacheStats counters;
public:
  TextCache()=default;
  TextCache(const TextCache&)=delete;
  ~TextCache(){clear();cairo_font_options_destroy(previous);cairo_font_options_destroy(current);if(font_map)g_object_unref(font_map);}
  TextCacheStats stats()const{auto out=counters;out.entries=lru.size();return out;}
  LayoutLease get(cairo_t* c,const std::string& s,int width,int px,bool bold,const std::string& family){
    auto uncached=[&]{
      auto* l=make_text_layout(c,s,width,px,bold,family);return LayoutLease{l,OwnedLayout(l)};
    };
    cairo_matrix_t m;cairo_get_matrix(c,&m);
    // Animated transforms are deliberately uncached. Their matrices vary
    // per lane/frame and must not contaminate the static glyph layouts.
    if(m.xy!=0||m.yx!=0||m.x0!=0||m.y0!=0||s.size()>256||family.size()>128){
      ++counters.bypassed;return uncached();
    }
    double dx,dy,ox,oy;
    auto* surface=cairo_get_target(c);
    cairo_surface_get_device_scale(surface,&dx,&dy);
    cairo_surface_get_device_offset(surface,&ox,&oy);
    cairo_get_font_options(c,current);
    // Pango >= 1.32.6 supplies a default map per calling thread.
    // Each worker constructs, uses and destroys its own layouts.
    auto* map=pango_cairo_font_map_get_default();
    const unsigned serial=pango_font_map_get_serial(map);
    if(m.xx!=scale_x||m.yy!=scale_y||dx!=device_x||dy!=device_y||ox!=offset_x||oy!=offset_y||
       map!=font_map||serial!=font_serial||!cairo_font_options_equal(current,previous)){
      clear();scale_x=m.xx;scale_y=m.yy;device_x=dx;device_y=dy;offset_x=ox;offset_y=oy;
      font_serial=serial;if(map!=font_map){if(font_map)g_object_unref(font_map);font_map=PANGO_FONT_MAP(g_object_ref(map));}
      std::swap(current,previous);
    }
    const KeyView key{s,family,width,px,bold};
    auto found=lru.end();
    // Tiny working sets are cheaper to scan than to hash long labels.
    if(lru.size()<=16){
      for(auto it=lru.begin();it!=lru.end();++it)
        if(it->key.value==s&&it->key.family==family&&it->key.width==width&&it->key.px==px&&it->key.bold==bold){found=it;break;}
    }else if(auto it=index.find(key);it!=index.end())found=it->second;
    if(found!=lru.end()){
      ++counters.hits;auto* layout=found->layout.get();
      lru.splice(lru.begin(),lru,found);return {layout,{}};
    }
    ++counters.misses;
    OwnedLayout layout(make_text_layout(c,s,width,px,bold,family));
    auto* raw=layout.get();
    // Prepare potentially allocating objects before changing the LRU.
    Entry entry{{s,family,width,px,bold},std::move(layout)};
    if(lru.size()==128){
      auto victim=std::prev(lru.end());
      auto node=index.extract(victim->key.view());
      *victim=std::move(entry);
      node.key()=victim->key.view();
      index.insert(std::move(node)); // capacity was reserved on first insert
      lru.splice(lru.begin(),lru,victim);
    }else{
      lru.push_front(std::move(entry));
      try{
        if(index.empty())index.reserve(129);
        index.emplace(lru.front().key.view(),lru.begin());
      }catch(...){lru.pop_front();throw;}
    }
    return {raw,{}};
  }
};
// Cache lifetime is the image surface lifetime, not global or thread-local.
// The surface is owned by a single serialized painter.
inline cairo_user_data_key_t text_cache_key;
inline TextCache* surface_text_cache(cairo_surface_t* s){return static_cast<TextCache*>(cairo_surface_get_user_data(s,&text_cache_key));}
inline bool enable_text_cache(cairo_surface_t* s){
  if(surface_text_cache(s))return true;
  if(cairo_surface_status(s)!=CAIRO_STATUS_SUCCESS)return false;
  auto cache=std::make_unique<TextCache>();
  if(cairo_surface_set_user_data(s,&text_cache_key,cache.get(),[](void* p){delete static_cast<TextCache*>(p);})!=CAIRO_STATUS_SUCCESS)return false;
  cache.release();return true;
}
inline TextCacheStats text_cache_stats(cairo_surface_t* s){
  auto* cache=surface_text_cache(s);return cache?cache->stats():TextCacheStats{};
}
}
