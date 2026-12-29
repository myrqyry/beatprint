#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

// Conditional set-membership estimator. The caller must establish or explicitly
// assume that these brackets contain
// the host instant of the exact map sample (including timestamp uncertainty).
namespace jkps {
struct ClockRange { double lo, hi; bool operator==(const ClockRange&)const=default; };
struct ClockObservation { double map, earliest, latest; };
class ClockBounds {
  std::array<ClockObservation, 32> points{};
  std::size_t n = 0;
  double newest = 0;
  std::uint64_t epoch = 0;
  bool active = false;
  std::optional<ClockRange> beta;
  static constexpr double beta_min = 1.0/2.25, beta_max = 1.0/0.45;
  static bool finite(ClockObservation p) {
    return std::isfinite(p.map) && std::isfinite(p.earliest) &&
           std::isfinite(p.latest) && p.earliest <= p.latest &&
           std::abs(p.map) <= 1e8 && std::abs(p.earliest) <= 1e12 &&
           std::abs(p.latest) <= 1e12;
  }
  std::optional<ClockRange> inverse_rate() const {
    if(n < 2 || points[n-1].map-points[0].map < 400) return {};
    ClockRange b{beta_min,beta_max};
    for(std::size_t i=0;i<n;++i) for(std::size_t j=0;j<i;++j) {
      const double d=points[i].map-points[j].map;
      if(d<=0) return {};
      b.lo=std::max(b.lo,(points[i].earliest-points[j].latest)/d);
      b.hi=std::min(b.hi,(points[i].latest-points[j].earliest)/d);
    }
    if(b.lo>b.hi) return {};
    return b;
  }
  bool fresh(double now) const {
    return active && n && std::isfinite(now) && now>=newest && now-newest<=500;
  }
public:
  void reset() { n=0; active=false; beta.reset(); }
  // Epoch is supplied by the adapter; break, pause, no-data and unqualified
  // timing must invalidate, not train. arrival must be local monotonic.
  bool observe(std::uint64_t e, bool playing, double arrival,
               std::optional<ClockObservation> p) {
    if(!playing || !p || !finite(*p) || !std::isfinite(arrival) ||
       p->latest>arrival || arrival-p->earliest>1002) { reset(); return false; }
    if(!active || epoch!=e || arrival-newest>500) { reset(); epoch=e; active=true; }
    else if(arrival<=newest) { reset(); return false; }
    if(n && p->map<=points[n-1].map) { reset(); epoch=e; active=true; }
    newest=arrival;
    if(n==points.size()) { std::move(points.begin()+1,points.end(),points.begin()); --n; }
    points[n++]=*p;
    // Check contradictions even before the 400 ms acquisition threshold.
    for(std::size_t i=0;i<n;++i) for(std::size_t j=0;j<i;++j) {
      const double d=points[i].map-points[j].map;
      if(d<=0 || points[i].earliest-points[j].latest>beta_max*d ||
         points[i].latest-points[j].earliest<beta_min*d) { reset(); return false; }
    }
    beta=inverse_rate();
    if(n>=2 && points[n-1].map-points[0].map>=400 && !beta) {
      reset(); return false;
    }
    return true;
  }
  std::optional<ClockRange> rate(double now) const {
    if(!fresh(now)) return {};
    auto b=beta; if(!b) return {};
    return ClockRange{1/b->hi,1/b->lo};
  }
  std::optional<ClockRange> host_at(double map,double now) const {
    if(!fresh(now) || !std::isfinite(map) ||
       map<points[0].map-500 || map>points[n-1].map+500) return {};
    auto b=beta; if(!b) return {};
    ClockRange h{-1e15,1e15};
    for(std::size_t i=0;i<n;++i) {
      double d=map-points[i].map;
      h.lo=std::max(h.lo,points[i].earliest+std::min(d*b->lo,d*b->hi));
      h.hi=std::min(h.hi,points[i].latest+std::max(d*b->lo,d*b->hi));
    }
    if(h.lo>h.hi) return {};
    return h;
  }
  std::optional<ClockRange> map_at(double host,double now) const {
    auto a=rate(now);
    if(!a || !std::isfinite(host) || host<points[0].earliest-500 ||
       host>points[n-1].latest+500) return {};
    ClockRange m{-1e15,1e15};
    for(std::size_t i=0;i<n;++i){
      const auto& p=points[i];
      const double l=host-p.latest,u=host-p.earliest;
      m.lo=std::max(m.lo,p.map+std::min(l*a->lo,l*a->hi));
      m.hi=std::min(m.hi,p.map+std::max(u*a->lo,u*a->hi));
    }
    if(m.lo>m.hi)return {};
    return m;
  }
  // Only the intersection of the observations' guaranteed host coverage
  // is eligible for retrodictive analytics, never an extrapolated "now".
  std::optional<ClockRange> covered(double now)const{
    if(!rate(now)||points[0].latest>points[n-1].earliest)return {};
    return ClockRange{points[0].latest,points[n-1].earliest};
  }
};
}
