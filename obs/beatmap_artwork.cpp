#include "beatmap_artwork.hpp"
#include "local_http.hpp"
#include <QBuffer>
#include <QImageReader>
#include <QImage>
#include <QColor>
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#include <map>
#include <tuple>
#include <atomic>
namespace jkps {
namespace {
constexpr size_t max_bytes=8*1024*1024;
void copy_pixels(const QImage& img,std::vector<uint32_t>& dest){
  dest.resize(size_t(img.width())*img.height());
  for(int y=0;y<img.height();++y)
    std::memcpy(dest.data()+size_t(y)*img.width(),img.constScanLine(y),size_t(img.width())*4);
}
std::pair<uint32_t,uint32_t> palette(const QImage& img){
  // Weighted hue bins avoid averaging complementary colors into gray.
  struct Bin{double weight=0,r=0,g=0,b=0;};
  std::array<Bin,24> bins{};
  double neutral_r=0,neutral_g=0,neutral_b=0,n=0;
  for(int y=0;y<img.height();++y)for(int x=0;x<img.width();++x){
    auto c=img.pixelColor(x,y);if(c.alpha()<128)continue;
    neutral_r+=c.redF();neutral_g+=c.greenF();neutral_b+=c.blueF();++n;
    double sat=c.hsvSaturationF(),val=c.valueF(),hue=c.hsvHueF();
    if(hue<0||sat<.15||val<.13)continue;
    double w=sat*sat*std::sqrt(val);
    auto& b=bins[std::clamp(int(hue*24),0,23)];
    b.weight+=w;b.r+=c.redF()*w;b.g+=c.greenF()*w;b.b+=c.blueF()*w;
  }
  auto dominant=std::max_element(bins.begin(),bins.end(),[](auto a,auto b){return a.weight<b.weight;});
  auto b=*dominant;
  auto color=[](const Bin& bin){
    return QColor::fromRgbF(bin.r/bin.weight,bin.g/bin.weight,bin.b/bin.weight);
  };
  QColor c=b.weight>0?color(b):
    n>0?QColor::fromRgbF(neutral_r/n,neutral_g/n,neutral_b/n):QColor(180,180,180);
  // Keep the existing accent mode's brightness rule.
  double hue=c.hsvHueF(),sat=c.hsvSaturationF(),val=std::max(.68,double(c.valueF()));
  c=QColor::fromHsvF(std::max(0.,hue),sat,val);
  auto pack=[](QColor c){return 0xff000000u|uint32_t(c.red())|(uint32_t(c.green())<<8)|(uint32_t(c.blue())<<16);};
  QColor secondary=c;
  double best=0;
  const int main=int(dominant-bins.begin());
  for(int i=0;i<int(bins.size());++i){
    int distance=std::abs(i-main);distance=std::min(distance,24-distance);
    // Pick a materially distinct, populated hue cluster; monochrome uses tonal variants.
    if(distance<3||bins[i].weight<b.weight*.10||bins[i].weight<=0)continue;
    const double score=bins[i].weight*(.5+distance/12.);
    if(score>best){best=score;secondary=color(bins[i]);}
  }
  return {pack(c),pack(secondary)};
}
size_t receive(char* p,size_t sz,size_t count,void* ctx){
  auto& out=*static_cast<std::string*>(ctx);
  if(sz && count>(max_bytes-out.size())/sz)return 0;
  try{out.append(p,sz*count);return sz*count;}catch(...){return 0;}
}
}
std::shared_ptr<const BeatmapArt> decode_beatmap_art(std::string_view bytes){
  if(bytes.empty()||bytes.size()>max_bytes)return {};
  QByteArray encoded=QByteArray::fromRawData(bytes.data(),qsizetype(bytes.size()));
  QBuffer buffer(&encoded);buffer.open(QIODevice::ReadOnly);
  QImageReader reader(&buffer);reader.setDecideFormatFromContent(true);
  auto format=reader.format().toLower();
  if(format!="png"&&format!="jpeg"&&format!="jpg"&&format!="webp")return {};
  auto dim=reader.size();
  if(!dim.isValid()||dim.width()>8192||dim.height()>8192||int64_t(dim.width())*dim.height()>24000000)return {};
  auto scaled=dim;scaled.scale(640,640,Qt::KeepAspectRatio);
  if(dim.width()>640||dim.height()>640)reader.setScaledSize(scaled);
  reader.setAutoTransform(true);
  auto img=reader.read();
  if(img.isNull())return {};
  if(img.width()>640||img.height()>640)img=img.scaled(640,640,Qt::KeepAspectRatio,Qt::SmoothTransformation);
  img=img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
  auto small=img.scaled(24,24,Qt::KeepAspectRatio,Qt::SmoothTransformation);
  if(small.isNull())return {};
  auto result=std::make_shared<BeatmapArt>();
  result->width=img.width();result->height=img.height();
  result->blur_width=small.width();result->blur_height=small.height();
  auto [primary,secondary]=palette(small);
  result->accent=primary;result->theme=make_artwork_palette(primary,secondary);
  copy_pixels(img,result->pixels);copy_pixels(small,result->blurred);
  return result;
}
std::shared_ptr<const BeatmapArt> fetch_beatmap_art(TelemetryProvider provider,int port){
  if(provider==TelemetryProvider::AppBridge)return {};
  if(port<1||port>65535||!initialize_curl())return {};
  std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(curl_easy_init(),curl_easy_cleanup);
  if(!curl)return {};
  std::string bytes,url="http://127.0.0.1:"+std::to_string(port)+
    (provider==TelemetryProvider::StreamCompanion?"/backgroundImage":"/files/beatmap/background");
  auto* h=curl.get();
  curl_easy_setopt(h,CURLOPT_URL,url.c_str());curl_easy_setopt(h,CURLOPT_PROXY,"");
  curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,0L);curl_easy_setopt(h,CURLOPT_NOSIGNAL,1L);
  curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT_MS,200L);curl_easy_setopt(h,CURLOPT_TIMEOUT_MS,1200L);
  curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,receive);curl_easy_setopt(h,CURLOPT_WRITEDATA,&bytes);
  if(curl_easy_perform(h)!=CURLE_OK)return {};
  long status=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status);
  return status==200?decode_beatmap_art(bytes):nullptr;
}
namespace {
using Clock=std::chrono::steady_clock;
using ArtKey=std::tuple<TelemetryProvider,int,std::string,uint64_t>;
ArtKey art_key(const ArtRequest& req){return {req.provider,req.port,req.key,req.continuity};}
struct ArtEntry {
  const ArtRequest request;
  unsigned clients=1,attempts=0;
  bool in_flight=false,finished=false;
  Clock::time_point due=Clock::now()+std::chrono::milliseconds(150);
  std::atomic<std::shared_ptr<const BeatmapArt>> result;
  explicit ArtEntry(ArtRequest req):request(std::move(req)){}
};
// Provider artwork endpoints return the current image, not an immutable
// map-addressed object. Coalesce active requests but never keep results
// after the last consumer leaves. Revisited maps require a fresh fetch.
class ArtworkRegistry {
  std::mutex mutex;
  std::condition_variable cv;
  bool stopping=false;
  std::map<ArtKey,std::shared_ptr<ArtEntry>> entries;
  std::thread worker;
public:
  ArtworkRegistry():worker([this]{run();}){}
  ~ArtworkRegistry(){
    {std::lock_guard lock(mutex);stopping=true;cv.notify_all();}
    worker.join();
  }
  std::shared_ptr<ArtEntry> acquire(const ArtRequest& request){
    std::lock_guard lock(mutex);
    auto key=art_key(request);
    auto it=entries.find(key);
    if(it!=entries.end()){++it->second->clients;return it->second;}
    auto entry=std::make_shared<ArtEntry>(request);
    entries.emplace(std::move(key),entry);cv.notify_all();return entry;
  }
  void release(const std::shared_ptr<ArtEntry>& entry){
    std::lock_guard lock(mutex);
    if(--entry->clients==0){
      auto it=entries.find(art_key(entry->request));
      if(it!=entries.end()&&it->second==entry)entries.erase(it);
      cv.notify_all();
    }
  }
private:
  void run(){
    using namespace std::chrono_literals;
    std::unique_lock lock(mutex);
    while(!stopping){
      std::shared_ptr<ArtEntry> selected;
      auto due=Clock::time_point::max();
      for(auto& [key,entry]:entries){
        if(!entry->finished&&!entry->in_flight&&entry->due<due){
          selected=entry;due=entry->due;
        }
      }
      if(!selected){cv.wait(lock);continue;}
      if(due>Clock::now()){cv.wait_until(lock,due);continue;}
      selected->in_flight=true;++selected->attempts;
      lock.unlock();
      std::shared_ptr<const BeatmapArt> art;
      try{art=fetch_beatmap_art(selected->request.provider,selected->request.port);}catch(...){}
      lock.lock();
      selected->in_flight=false;
      if(stopping||!selected->clients)continue;
      if(art){selected->result.store(std::move(art));selected->finished=true;}
      else if(selected->attempts>=3)selected->finished=true;
      else selected->due=Clock::now()+(selected->attempts==1?1s:3s);
    }
  }
};
ArtworkRegistry& artwork_registry(){static ArtworkRegistry registry;return registry;}
}
struct ArtworkWorker::Impl {
  mutable std::mutex mutex;
  ArtRequest request;
  std::shared_ptr<ArtEntry> entry;
  ~Impl(){if(entry)artwork_registry().release(entry);}
};
ArtworkWorker::ArtworkWorker():impl(std::make_unique<Impl>()){}
ArtworkWorker::~ArtworkWorker()=default;
void ArtworkWorker::configure(ArtRequest request){
  std::lock_guard lock(impl->mutex);
  if(impl->request==request&&(impl->entry||request.key.empty()))return;
  if(impl->entry){artwork_registry().release(impl->entry);impl->entry.reset();}
  impl->request=std::move(request);
  if(!impl->request.key.empty()&&impl->request.key.size()<=256&&impl->request.port>=1&&impl->request.port<=65535){
    try{impl->entry=artwork_registry().acquire(impl->request);}catch(...){}
  }
}
std::shared_ptr<const BeatmapArt> ArtworkWorker::snapshot()const{
  std::lock_guard lock(impl->mutex);
  return impl->entry?impl->entry->result.load():nullptr;
}
}
