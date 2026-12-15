#include "photo_palette.hpp"
#include "artwork_theme.hpp"
#include <QBuffer>
#include <QImageReader>
#include <vector>
namespace jkps {
namespace {
double dist(OKLab a,OKLab b){
  return (a.l-b.l)*(a.l-b.l)+(a.a-b.a)*(a.a-b.a)+(a.b-b.b)*(a.b-b.b);
}
struct Bucket{int count=0;unsigned r=0,g=0,b=0;};
struct Sample{OKLab lab;uint32_t color;int weight;};
}
std::optional<PhotoPalette> photo_palette(const QImage& original){
  if(original.isNull())return {};
  // Fixed resolution, no content is retained or sent out. Ignore transparent pixels.
  const auto image=original.scaled(QSize(160,160),Qt::KeepAspectRatio,Qt::FastTransformation).convertToFormat(QImage::Format_ARGB32);
  std::vector<Bucket> bins(32768);int total=0;
  for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
    const auto p=image.pixel(x,y);if(qAlpha(p)<160)continue;
    const unsigned r=qRed(p),g=qGreen(p),b=qBlue(p);
    auto& bin=bins[(r>>3)*1024+(g>>3)*32+(b>>3)];
    ++bin.count;bin.r+=r;bin.g+=g;bin.b+=b;++total;
  }
  if(!total)return {};
  std::vector<Sample> samples;
  for(const auto& bin:bins)if(bin.count){
    auto c=0xff000000u|(bin.r/bin.count)|((bin.g/bin.count)<<8)|((bin.b/bin.count)<<16);
    samples.push_back({to_oklab(c),c,bin.count});
  }
  // Weighted deterministic k-means in OKLab. Stable input order and tie-breaks.
  auto dominant=std::max_element(samples.begin(),samples.end(),[](auto& a,auto& b){return a.weight<b.weight;});
  std::vector<OKLab> centers{dominant->lab};
  for(int i=1;i<3;++i){
    double best=0;const Sample* next=nullptr;
    for(auto& s:samples){
      double distance=1;for(auto center:centers)distance=std::min(distance,dist(s.lab,center));
      double score=s.weight*distance;
      if(distance>.0025&&score>best){best=score;next=&s;}
    }
    if(!next)break;
    centers.push_back(next->lab);
  }
  std::vector<int> weights(centers.size());
  for(int iteration=0;iteration<7;++iteration){
    std::vector<OKLab> sums(centers.size());std::fill(weights.begin(),weights.end(),0);
    for(auto s:samples){
      size_t n=0;
      for(size_t i=1;i<centers.size();++i)if(dist(s.lab,centers[i])<dist(s.lab,centers[n]))n=i;
      auto& sum=sums[n];sum.l+=s.lab.l*s.weight;sum.a+=s.lab.a*s.weight;sum.b+=s.lab.b*s.weight;weights[n]+=s.weight;
    }
    for(size_t i=0;i<centers.size();++i)if(weights[i]){
      auto v=sums[i];centers[i]={v.l/weights[i],v.a/weights[i],v.b/weights[i]};
    }
  }
  const auto first=size_t(std::max_element(weights.begin(),weights.end())-weights.begin());
  PhotoPalette out{from_oklab(centers[first]),0};
  int best=0;
  for(size_t i=0;i<centers.size();++i)if(i!=first&&weights[i]>best&&weights[i]*20>=total&&dist(centers[i],centers[first])>.0081){
    best=weights[i];out.secondary=from_oklab(centers[i]);
  }
  return out;
}
std::optional<PhotoPalette> decode_photo_palette(const QByteArray& bytes){
  if(bytes.isEmpty()||bytes.size()>8*1024*1024)return {};
  QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);
  QImageReader reader(&buffer);reader.setDecideFormatFromContent(true);
  const auto format=reader.format().toLower();
  if(format!="png"&&format!="jpeg"&&format!="jpg"&&format!="webp")return {};
  const auto size=reader.size();
  if(!size.isValid()||size.width()>8192||size.height()>8192||qint64(size.width())*size.height()>24000000)return {};
  auto target=size;target.scale(160,160,Qt::KeepAspectRatio);
  reader.setScaledSize(target);reader.setAutoTransform(true);
  return photo_palette(reader.read());
}
}
