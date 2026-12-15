#pragma once
#include "overlay_model.hpp"
#include <cairo/cairo.h>
#include <librsvg/rsvg.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace jkps {
// Immutable, premultiplied native ARGB32 pixels. No live Cairo objects
// are shared across editor, synchronous and asynchronous painters.
struct SvgPixels {
  int width=0,height=0,stride=0;
  std::vector<uint8_t> pixels;
};
using SvgImage=std::shared_ptr<const SvgPixels>;
struct SvgSpec {
  std::string idle,pressed;
  bool replace=false,tint=true,label=false;
  bool operator==(const SvgSpec&)const=default;
  bool empty()const{return idle.empty() && pressed.empty();}
};
// Rasterize once per artwork/geometry update, never parse SVG per frame.
// Loading from bytes without a base URI prevents relative/external file lookup.
inline std::vector<unsigned char> read_regular_file(const std::string& path,size_t limit){
  if(path.empty() || path.size()>4096)return {};
  int fd=::open(path.c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC);
  if(fd<0)return {};
  struct File{int fd;~File(){::close(fd);}} file{fd};
  struct stat st{};
  if(fstat(fd,&st)!=0 || !S_ISREG(st.st_mode) || st.st_size<=0 || st.st_size>static_cast<off_t>(limit))return {};
  std::vector<unsigned char> bytes;
  bytes.reserve(static_cast<size_t>(st.st_size));
  unsigned char buffer[8192];
  while(bytes.size()<=limit){
    auto n=::read(fd,buffer,sizeof buffer);
    if(n<0 && errno==EINTR)continue;
    if(n<0)return {};
    if(n==0)break;
    bytes.insert(bytes.end(),buffer,buffer+n);
  }
  if(bytes.empty() || bytes.size()>limit)return {};
  return bytes;
}
inline SvgImage raster_svg(const std::vector<unsigned char>& bytes,int width,int height){
  if(bytes.empty() || bytes.size()>512*1024)return {};
  // SVGZ and external entities are deliberately not accepted.
  if(bytes[0]!=0xef && bytes[0]!=0x3c && bytes[0]!=0x20 && bytes[0]!=0x09 && bytes[0]!=0x0a && bytes[0]!=0x0d)return {};
  std::string raw(bytes.begin(),bytes.end());
  if(raw.find("<!DOCTYPE")!=std::string::npos || raw.find("<!ENTITY")!=std::string::npos)return {};
  GError* error=nullptr;
  auto* handle=rsvg_handle_new_from_data(bytes.data(),bytes.size(),&error);
  if(error)g_error_free(error);
  if(!handle)return {};
  std::unique_ptr<RsvgHandle,decltype(&g_object_unref)> doc(handle,g_object_unref);
  width=std::clamp(width,1,1024);height=std::clamp(height,1,256);
  std::unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)> result(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,width,height),cairo_surface_destroy);
  if(cairo_surface_status(result.get())!=CAIRO_STATUS_SUCCESS)return {};
  auto* c=cairo_create(result.get());
  RsvgRectangle viewport{0,0,double(width),double(height)};
  // render_document fits the SVG viewBox in this viewport and respects preserveAspectRatio.
  error=nullptr;
  bool ok=rsvg_handle_render_document(handle,c,&viewport,&error);
  if(error)g_error_free(error);
  cairo_destroy(c);
  if(!ok || cairo_surface_status(result.get())!=CAIRO_STATUS_SUCCESS)return {};
  cairo_surface_flush(result.get());
  auto image=std::make_shared<SvgPixels>();
  image->width=width;image->height=height;image->stride=cairo_image_surface_get_stride(result.get());
  const auto* data=cairo_image_surface_get_data(result.get());
  image->pixels.assign(data,data+size_t(image->stride)*height);
  return image;
}
inline SvgImage load_svg(const std::string& path,int width,int height){
  return raster_svg(read_regular_file(path,512*1024),width,height);
}
inline void draw_svg(cairo_t* c,const SvgImage& image,double x,double y,double w,double h,std::optional<uint32_t> tint){
  if(!image || w<=0 || h<=0)return;
  // Cairo's source surface wrapper is private to this draw and only
  // reads immutable pixels. Restore the context before releasing it.
  auto* surface=cairo_image_surface_create_for_data(const_cast<unsigned char*>(image->pixels.data()),
    CAIRO_FORMAT_ARGB32,image->width,image->height,image->stride);
  if(cairo_surface_status(surface)!=CAIRO_STATUS_SUCCESS){cairo_surface_destroy(surface);return;}
  cairo_save(c);cairo_rectangle(c,x,y,w,h);cairo_clip(c);
  cairo_translate(c,x,y);
  cairo_scale(c,w/image->width,h/image->height);
  if(tint){
    auto v=*tint;
    cairo_set_source_rgba(c,(v&255)/255.,((v>>8)&255)/255.,((v>>16)&255)/255.,((v>>24)&255)/255.);
    cairo_mask_surface(c,surface,0,0);
  }else{
    cairo_set_source_surface(c,surface,0,0);cairo_paint(c);
  }
  cairo_restore(c);cairo_surface_destroy(surface);
}
inline uint32_t readable_icon_tint(uint32_t desired,uint32_t background){
  auto luminance=[](uint32_t value){
    auto channel=[](double v){v/=255.;return v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);};
    return .2126*channel(value&255)+.7152*channel((value>>8)&255)+.0722*channel((value>>16)&255);
  };
  const double fg=luminance(desired),bg=luminance(background);
  const double ratio=(std::max(fg,bg)+.05)/(std::min(fg,bg)+.05);
  if(ratio>=3.)return desired;
  return (desired&0xff000000)|(((bg+.05)/.05>1.05/(bg+.05))?0x000000:0xffffff);
}
struct SvgPair {
  SvgSpec spec;
  SvgImage idle,pressed;
  int width=0,height=0;
};
inline SvgPair prepare_svg(const SvgSpec& spec,int width,int height){
  SvgPair pair{spec,{}, {},width,height};
  if(!spec.empty()){
    // Keep cache aspect consistent, including unusually wide custom keycaps.
    const double scale=std::min({1.,1024./std::max(1,width),256./std::max(1,height)});
    int rw=std::max(1,int(width*scale)),rh=std::max(1,int(height*scale));
    pair.idle=load_svg(spec.idle,rw,rh);
    pair.pressed=spec.pressed==spec.idle?pair.idle:load_svg(spec.pressed,rw,rh);
  }
  return pair;
}
inline SvgImage select_svg(const SvgPair& pair,bool down){
  if(down && pair.pressed)return pair.pressed;
  return pair.idle;
}
}
