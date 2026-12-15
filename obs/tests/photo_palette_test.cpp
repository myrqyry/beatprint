#include "photo_palette.hpp"
#include <QBuffer>
#include <stdexcept>
#include <iostream>
using namespace jkps;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(){
  QImage image(100,100,QImage::Format_ARGB32);
  image.fill(qRgba(255,255,255,0));
  for(int y=0;y<70;++y)for(int x=0;x<70;++x)image.setPixel(x,y,qRgb(180,72,30));
  for(int y=70;y<100;++y)for(int x=0;x<70;++x)image.setPixel(x,y,qRgb(239,230,211));
  auto p=photo_palette(image);
  check(p&&p->coat==0xff1e48b4&&p->secondary==0xffd3e6ef,"dominant and secondary opaque colors; transparent pixels ignored");
  check(photo_palette(image)==p,"repeatable palette");
  QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);check(image.save(&buffer,"PNG"),"fixture PNG");
  check(decode_photo_palette(bytes)==p,"actual bounded PNG decode");
  image.fill(Qt::transparent);check(!photo_palette(image),"empty alpha rejected");
  check(!decode_photo_palette("<svg xmlns='http://www.w3.org/2000/svg' width='100' height='100'/>"),"SVG rejected");
  check(!decode_photo_palette(QByteArray(8*1024*1024+1,'a')),"byte limit");
  std::cout<<"Local photo palette: deterministic colors, alpha, decoding and limits PASS\n";
}
