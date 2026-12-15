#include "beatmap_view.hpp"
#include "stream_companion.hpp"
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool v,const char* m){if(!v)throw std::runtime_error(m);}
int main(){
  ScTokens sc;
  auto s=sc.apply(R"({"status":2,"mapid":12,"time":1.25,"totaltime":4000,"mapTimingPoints":[{"startTime":100,"beatLength":500},{"startTime":1100,"beatLength":250},{"startTime":800,"beatLength":-50}],"mapStrains":{"2000":3,"0":1,"1000":5,"bad":6,"3000":-1}})");
  check(s && s->map_time_ms==1250 && s->map_length_ms==4000,"SC seconds to chart milliseconds");
  check(s->timing.size()==2 && s->strain.size()==3 && s->strain[1].time==1000,"sort valid chart data");
  auto ticks=map_ticks(s->timing,0,1800,2);
  check(ticks.size()==10 && ticks.front().time==100 && ticks[4].time==1100 && ticks[4].major,"beat boundaries restart at new timing point");
  check(ticks[5].time==1225 && !ticks[5].major,"subdivision uses changed beat duration");
  check(map_ticks(s->timing,-1000,0,2).empty(),"no invented phase before first timing point");
  s=sc.apply(R"({"time":2})");
  check(s && s->map_time_ms==2000 && s->strain.size()==3,"delta retains chart");
  s=sc.apply(R"({"mapid":13,"time":0})");
  check(s && s->timing.empty() && s->strain.empty(),"map change invalidates old chart data");
  s=parse_tosu(R"({"state":{"number":2},"beatmap":{"time":{"live":500,"lastObject":2000}},"performance":{"graph":{"xaxis":[0,500,1000,1500],"series":[{"name":"aim","data":[-100,3,1,2]},{"name":"speed","data":[-50,1,5,3]}]}}})");
  check(s && s->map_time_ms==500 && s->map_length_ms==2000 && s->strain.size()==3 && s->strain[1].value==5,"tosu max available skill strain and no padding");
  check(s->timing.empty(),"do not invent beat timing from common BPM");
  std::vector<MapStrain> long_map;
  for(int i=0;i<5000;++i)long_map.push_back({double(i),i==3456?10000.:1.});
  normalize_strain(long_map);
  check(long_map.size()==max_map_points && long_map.front().time==0 && long_map.back().time==4999 &&
        std::any_of(long_map.begin(),long_map.end(),[](auto p){return p.value==10000.;}),"bounded graph retains peaks and endpoints");
  std::cout<<"beatmap data and tempo changes PASS\n";
}
