#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
namespace jkps {
struct RenderSummary {uint64_t count=0;size_t retained=0;double p50=0,p95=0,p99=0;};
class RenderSamples {
  std::array<double,2048> samples{};
  uint64_t count=0;
public:
  void add(double us){samples[count%samples.size()]=us;++count;}
  RenderSummary summary()const{
    auto n=std::min<uint64_t>(count,samples.size());
    RenderSummary result{count,size_t(n)};
    if(!n)return result;
    std::vector<double> sorted(samples.begin(),samples.begin()+n);std::sort(sorted.begin(),sorted.end());
    auto quantile=[&](double p){return sorted[size_t(std::ceil(p*n))-1];};
    result.p50=quantile(.5);result.p95=quantile(.95);result.p99=quantile(.99);return result;
  }
};
}
