#include "svg_art.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unistd.h>
using namespace jkps;
void check(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
int main(){
  const std::string path="/tmp/jkps-svg-test-"+std::to_string(getpid())+".svg";
  struct Cleanup{std::string path;~Cleanup(){std::filesystem::remove(path);}} cleanup{path};
  {std::ofstream f(path);f<<"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 20 10'><rect width='20' height='10' fill='#ff0000'/></svg>";}
  auto art=load_svg(path,100,100);
  check(art && art->width==100&&art->height==100&&art->pixels.size()==size_t(art->stride)*100,"load vector");
  auto* s=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,100,100);
  auto* c=cairo_create(s);
  draw_svg(c,art,0,0,100,100,std::nullopt);
  cairo_surface_flush(s);
  auto px=[&](int x,int y){return reinterpret_cast<uint32_t*>(cairo_image_surface_get_data(s)+y*cairo_image_surface_get_stride(s))[x];};
  check(px(50,50)==0xffff0000 && px(50,5)==0,"preserve SVG colors, aspect and alpha");
  cairo_set_operator(c,CAIRO_OPERATOR_CLEAR);cairo_paint(c);cairo_set_operator(c,CAIRO_OPERATOR_OVER);
  draw_svg(c,art,0,0,100,100,0xff00ff00);
  cairo_surface_flush(s);check(px(50,50)==0xff00ff00 && px(50,5)==0,"tint alpha mask");
  cairo_destroy(c);cairo_surface_destroy(s);
  check(!load_svg("/tmp/jkps-missing-svg",100,100),"missing artwork safe");
  {std::ofstream f(path);f<<"not svg";}
  check(!load_svg(path,100,100),"invalid artwork safe");
  {std::ofstream f(path);f<<std::string(512*1024+1,'x');}
  check(!load_svg(path,100,100),"size limit");
  check(!load_svg("/dev/zero",100,100),"reject special files");
  check(readable_icon_tint(0xffeeeeee,0xffeeeeee)==0xff000000,"light pressed icon gets dark contrast");
  check(readable_icon_tint(0xff222222,0xff222222)==0xffffffff,"dark pressed icon gets light contrast");
  check(readable_icon_tint(0xffeeeeee,0xff222222)==0xffeeeeee,"keep readable custom tint");
  std::cout<<"SVG raster, aspect, tint and invalid file checks PASS\n";
}
