#pragma once
#include "text_cache.hpp"
#include <limits>
#include <vector>

namespace jkps {
// A worker owns the cache, while each frame owns its pixel storage.
// Destroy the returned surface (and all drawing contexts) before moving,
// resizing or publishing the buffer, or before destroying this painter.
class RasterSurface {
  struct Destroy {void operator()(cairo_surface_t* s)const{if(s)cairo_surface_destroy(s);}};
  std::unique_ptr<TextCache> cache;
  int previous_width=0,previous_height=0;
public:
  using Surface=std::unique_ptr<cairo_surface_t,Destroy>;
  Surface create(std::vector<uint8_t>& pixels,int width,int height,int& stride,bool cache_text){
    stride=0;
    if(width<=0||height<=0)return {};
    const int row=cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32,width);
    if(row<=0||size_t(height)>std::numeric_limits<size_t>::max()/size_t(row))return {};
    const size_t bytes=size_t(row)*size_t(height);
    if(bytes>16*1024*1024)return {};
    pixels.resize(bytes);
    Surface surface(cairo_image_surface_create_for_data(pixels.data(),CAIRO_FORMAT_ARGB32,width,height,row));
    if(cairo_surface_status(surface.get())!=CAIRO_STATUS_SUCCESS)return {};
    if(width!=previous_width||height!=previous_height||!cache_text)cache.reset();
    previous_width=width;previous_height=height;
    if(cache_text){
      if(!cache)cache=std::make_unique<TextCache>();
      if(cairo_surface_set_user_data(surface.get(),&text_cache_key,cache.get(),nullptr)!=CAIRO_STATUS_SUCCESS)return {};
    }
    stride=row;
    return surface;
  }
};
}
