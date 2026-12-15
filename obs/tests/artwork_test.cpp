#include "beatmap_artwork.hpp"
#include "stream_companion.hpp"
#include "http_fixture.hpp"
#include <chrono>
#include <thread>
#include <QImage>
#include <QBuffer>
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
int main(){
  QImage src(960,540,QImage::Format_RGB32);src.fill(QColor(220,40,100));
  QByteArray bytes;QBuffer out(&bytes);out.open(QIODevice::WriteOnly);
  check(src.save(&out,"PNG"),"fixture PNG");
  auto a=decode_beatmap_art({bytes.constData(),size_t(bytes.size())});
  check(a && a->width==640 && a->height==360 && a->pixels.size()==640*360,"bounded resized artwork");
  check(a->blur_width<=32 && a->blur_height<=32 && !a->blurred.empty(),"small blurred backdrop");
  check((a->accent&255)>((a->accent>>8)&255)+40,"saturated artwork accent");
  // Dominant coral plus a substantial blue region produces a second hue family.
  QImage two(96,64,QImage::Format_RGB32);
  for(int y=0;y<two.height();++y)for(int x=0;x<two.width();++x)
    two.setPixelColor(x,y,x<64?QColor(220,40,100):QColor(25,90,220));
  QByteArray dual;QBuffer dual_out(&dual);dual_out.open(QIODevice::WriteOnly);
  check(two.save(&dual_out,"PNG"),"dual hue fixture");
  auto dual_art=decode_beatmap_art({dual.constData(),size_t(dual.size())});
  check(dual_art && (dual_art->theme.accent&255)>((dual_art->theme.accent>>16)&255),"primary coral hue");
  check(((dual_art->theme.highlight>>16)&255)>(dual_art->theme.highlight&255),"secondary blue highlight");
  check(contrast_ratio(dual_art->theme.surface,dual_art->theme.text)>4.5,"theme surface readability");
  check(!decode_beatmap_art("not an image"),"invalid image rejected");
  check(!decode_beatmap_art("<svg xmlns='http://www.w3.org/2000/svg'/>"),"SVG rejected");
  auto t=parse_tosu(R"({"state":{"number":2},"beatmap":{"checksum":"abcdef","version":"Insane","id":42,"title":"Song","artist":"Artist"}})");
  check(t && !t->art_key.empty() && t->difficulty=="Insane","tosu metadata");
  ScTokens sc;
  t=sc.apply(R"({"status":1,"mapid":12,"titleRoman":"Song","artistRoman":"Artist","diffName":"Hard","backgroundImageFileName":"bg.jpg"})");
  check(t && !t->art_key.empty() && t->difficulty=="Hard","SC metadata");
  auto key=t->art_key;t=sc.apply(R"({"combo":12})");
  check(t && t->art_key==key,"unchanged map uses same artwork key");
  t=sc.apply(R"({"mapid":13})");
  check(t && t->art_key!=key,"map change invalidates artwork");
  using namespace std::chrono_literals;
  jkps_test::HttpFixture http("{}",jkps_test::artwork_png());
  check(fetch_beatmap_art(TelemetryProvider::Tosu,http.port)!=nullptr,"tosu artwork HTTP");
  check(fetch_beatmap_art(TelemetryProvider::StreamCompanion,http.port)!=nullptr,"SC artwork HTTP");
  ArtworkWorker worker;
  ArtRequest req{TelemetryProvider::Tosu,http.port,"map-1"};
  worker.configure(req);
  for(int i=0;i<80&&!worker.snapshot();++i)std::this_thread::sleep_for(25ms);
  check(worker.snapshot()!=nullptr && http.art_requests==3,"worker fetches one artwork");
  for(int i=0;i<10;++i){worker.configure(req);std::this_thread::sleep_for(30ms);}
  check(http.art_requests==3,"same map never refetches");
  ArtworkWorker second,third;
  second.configure(req);third.configure(req);
  for(int i=0;i<80&&(!second.snapshot()||!third.snapshot());++i)std::this_thread::sleep_for(25ms);
  check(second.snapshot()==worker.snapshot()&&third.snapshot()==worker.snapshot()&&http.art_requests==3,"same endpoint and map share exact decoded artwork");
  second.configure({});third.configure({});
  check(!second.snapshot()&&!third.snapshot()&&worker.snapshot(),"detaching consumers preserves current artwork");
  req.key="map-2";worker.configure(req);
  check(!worker.snapshot(),"map change invalidates previous artwork immediately");
  for(int i=0;i<80&&!worker.snapshot();++i)std::this_thread::sleep_for(25ms);
  check(worker.snapshot()!=nullptr && http.art_requests==4,"new map fetch");
  // Two consumers attach before a fetch completes.
  req.key="map-3";worker.configure(req);second.configure(req);
  for(int i=0;i<80&&(!worker.snapshot()||!second.snapshot());++i)std::this_thread::sleep_for(25ms);
  check(worker.snapshot()&&worker.snapshot()==second.snapshot()&&http.art_requests==5,"coalesce simultaneous artwork fetch");
  second.configure({});
  // Do not reuse current-route responses after the final consumer leaves.
  worker.configure({});
  check(!worker.snapshot(),"disable retires cached art");
  worker.configure(req);
  for(int i=0;i<80&&!worker.snapshot();++i)std::this_thread::sleep_for(25ms);
  check(worker.snapshot()&&http.art_requests==6,"revisit refreshes mutable current-image route");
  worker.configure({});
  jkps_test::HttpFixture other("{}",jkps_test::artwork_png());
  req.port=other.port;worker.configure(req);
  for(int i=0;i<80&&!worker.snapshot();++i)std::this_thread::sleep_for(25ms);
  check(worker.snapshot()&&other.art_requests==1,"artwork scoped by endpoint");
  auto previous=worker.snapshot();
  req.continuity=123;
  worker.configure(req);
  check(!worker.snapshot(),"new telemetry epoch retires same map artwork");
  for(int i=0;i<80&&!worker.snapshot();++i)std::this_thread::sleep_for(25ms);
  check(worker.snapshot()&&worker.snapshot()!=previous&&other.art_requests==2,"new epoch refreshes mutable artwork route");
  worker.configure({});

  std::cout<<"artwork decoding, palette and identity PASS\n";
}
