#include "stream_companion.hpp"
#include "input_clock.hpp"
#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <QJsonDocument>
#include <QCryptographicHash>
#include <QJsonObject>
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <chrono>
namespace jkps {
namespace {
std::optional<double> numeric(QJsonValue v,double min,double max){
  if(!v.isDouble())return {};
  auto n=v.toDouble();return std::isfinite(n)&&n>=min&&n<=max?std::optional<double>(n):std::nullopt;
}
void clear_play(TosuSnapshot& s){
  s.hit300.reset();s.hit100.reset();s.hit50.reset();s.geki.reset();s.katu.reset();s.score.reset();s.best_combo.reset();
  s.misses.reset();s.slider_breaks.reset();s.in_break.reset();s.accuracy.reset();s.combo.reset();s.pp.reset();s.ur.reset();s.progress.reset();s.errors.clear();s.map_time_ms.reset();
}
}
std::optional<TosuSnapshot> ScTokens::apply(std::string_view message,bool* fresh_time){
  if(fresh_time)*fresh_time=false;
  if(message.size()>2*1024*1024)return {};
  QJsonParseError err;auto doc=QJsonDocument::fromJson(QByteArray(message.data(),qsizetype(message.size())),&err);
  if(err.error!=QJsonParseError::NoError||!doc.isObject())return {};
  auto j=doc.object();
  if(!state)state=TosuSnapshot{};
  if(j.contains("osuIsRunning")){
    auto v=j.value("osuIsRunning");
    std::optional<bool> next;
    if(v.isBool())next=v.toBool();
    else if(v.isDouble()&&(v.toInt(-1)==0||v.toInt(-1)==1)&&v.toDouble()==v.toInt(-1))next=v.toInt()==1;
    if(!next||!*next){state=TosuSnapshot{};status_known=false;map_id.reset();time.reset();total_time.reset();background_hash.clear();}
    running=next.value_or(false);
  }
  if(running&&!*running)return {};
  if(j.contains("status")){
    auto status=numeric(j.value("status"),0,63);
    if(!status||std::floor(*status)!=*status){
      state.reset();status_known=false;background_hash.clear();map_id.reset();time.reset();total_time.reset();return {};
    }
    bool playing=(int(*status)&2)!=0;
    if((status_known && state->playing!=playing)||(!status_known&&!playing)){
      clear_play(*state);time.reset();
    }
    state->playing=playing;state->context.activity=sc_activity(int(*status));status_known=true;
  }
  auto& s=*state;
  if(j.contains("gameMode"))s.context.mode=parse_mode(j.value("gameMode").toString().toStdString());
  if(j.contains("mapid")){
    auto id=numeric(j.value("mapid"),-1,1000000000);
    if(map_id!=id){
      // The token API sends changes only: unchanged map metadata remains valid.
      if(map_id){clear_play(s);time.reset();s.timing.clear();s.strain.clear();s.map_length_ms.reset();}
      map_id=id;
    }
  }
  if(j.contains("time")){
    auto next=numeric(j.value("time"),-600,100000);
    if(next&&time&&*next<*time-.5)clear_play(s);
    time=next;
    if(fresh_time)*fresh_time=bool(next);
  }
  if(j.contains("totaltime"))total_time=numeric(j.value("totaltime"),1,100000000);
  auto string=[&](const char* key,std::string& target){
    if(j.contains(key))target=j.value(key).toString().left(180).toStdString();
  };
  string("titleRoman",s.title);string("artistRoman",s.artist);string("mods",s.mods);string("diffName",s.difficulty);string("creator",s.mapper);
  if(j.contains("backgroundImageLocation")||j.contains("backgroundImageFileName")){
    auto path=j.value("backgroundImageLocation").toString();
    if(path.isEmpty())path=j.value("backgroundImageFileName").toString();
    background_hash=path.isEmpty()?std::string{}:QCryptographicHash::hash(path.left(4096).toUtf8(),QCryptographicHash::Sha256).toHex().toStdString();
  }
  s.art_key.clear();
  if(!s.title.empty()||!background_hash.empty()){
    QJsonArray identity{map_id?QJsonValue(*map_id):QJsonValue(),QString::fromStdString(s.title),QString::fromStdString(s.artist),QString::fromStdString(s.difficulty),QString::fromStdString(background_hash)};
    s.art_key=QCryptographicHash::hash(QJsonDocument(identity).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex().toStdString();
  }
  if(j.contains("mStars"))s.stars=numeric(j.value("mStars"),0,1000);
  if(j.contains("maxCombo")){s.map_combo=numeric(j.value("maxCombo"),0,10000000);if(s.map_combo&&std::floor(*s.map_combo)!=*s.map_combo)s.map_combo.reset();}
  if(j.contains("currentBpm"))s.bpm=numeric(j.value("currentBpm"),1,2000);
  if(j.contains("mapTimingPoints")){
    s.timing.clear();auto a=j.value("mapTimingPoints").toArray();
    // Refuse rather than truncate timing points: the final tempo must not become false.
    if(a.size()<=8192){
      for(const auto& item:a){
        auto o=item.toObject();auto t=numeric(o.value("startTime"),-600000,100000000),b=numeric(o.value("beatLength"),30,60000);
        if(t&&b)s.timing.push_back({*t,*b});
      }
      normalize_timing(s.timing);
    }
  }
  if(j.contains("mapStrains")){
    s.strain.clear();auto a=j.value("mapStrains").toObject();
    if(a.size()<=65536){
      for(auto it=a.begin();it!=a.end();++it){
        bool ok=false;double t=it.key().toDouble(&ok);auto v=numeric(it.value(),0,100000000);
        if(ok&&std::isfinite(t)&&t>=0&&t<=100000000&&v)s.strain.push_back({t,*v});
      }
      normalize_strain(s.strain);
    }
  }
  s.map_length_ms=total_time;
  if(status_known&&!s.playing){clear_play(s);return s;}
  auto num=[&](const char* key,std::optional<double>& target,double max){
    if(j.contains(key))target=numeric(j.value(key),0,max);
  };
  num("acc",s.accuracy,100);num("combo",s.combo,10000000);
  auto counter=[&](const char* key,std::optional<double>& target){
    if(j.contains(key)){target=numeric(j.value(key),0,10000000);if(target&&std::floor(*target)!=*target)target.reset();}
  };
  counter("miss",s.misses);counter("sliderBreaks",s.slider_breaks);
  counter("c300",s.hit300);counter("c100",s.hit100);counter("c50",s.hit50);
  counter("geki",s.geki);counter("katsu",s.katu);counter("currentMaxCombo",s.best_combo);
  if(j.contains("score")){s.score=numeric(j.value("score"),0,9007199254740991.);if(s.score&&std::floor(*s.score)!=*s.score)s.score.reset();}
  if(j.contains("isBreakTime")){
    auto v=j.value("isBreakTime");s.in_break.reset();
    if(v.isBool())s.in_break=v.toBool();
    else if(v.isDouble()&&(v.toDouble()==0||v.toDouble()==1))s.in_break=v.toDouble()==1;
  }
  num("ppIfMapEndsNow",s.pp,10000000);num("unstableRate",s.ur,100000);
  s.map_time_ms=time?std::optional<double>(*time*1000.):std::nullopt;
  if(time&&total_time)s.progress=std::clamp(*time*1000. / *total_time,0.,1.);else s.progress.reset();
  if(j.contains("hitErrors")){
    s.errors.clear();auto a=j.value("hitErrors").toArray();
    for(qsizetype i=std::max<qsizetype>(0,a.size()-64);i<a.size();++i)
      if(auto n=numeric(a.at(i),-2000,2000))s.errors.push_back(*n);
  }
  return status_known?state:std::nullopt;
}
namespace {
void run_local_websocket(int port,const std::string& route,const std::string& subscription,
                         bool full_state,const std::function<bool()>& cancelled,
                         const std::function<bool(std::string_view,int64_t)>& consume){
  if(port<1||port>65535||cancelled())return;
  namespace asio=boost::asio;namespace beast=boost::beast;namespace ws=beast::websocket;
  using tcp=asio::ip::tcp;using Error=boost::system::error_code;
  using namespace std::chrono_literals;
  using Clock=std::chrono::steady_clock;
  asio::io_context io;
  ws::stream<beast::tcp_stream> socket(io);
  beast::flat_buffer buffer(2*1024*1024);
  bool done=false,closing=false;
  auto last_message=Clock::now();
  const std::string host="127.0.0.1:"+std::to_string(port);
  socket.read_message_max(2*1024*1024);
  socket.set_option(ws::stream_base::timeout{full_state?500ms:2s,30s,true});
  auto failed=[&](Error ec){if(ec||closing){done=true;return true;}return false;};
  std::function<void()> read;
  read=[&]{
    socket.async_read(buffer,[&](Error ec,size_t){
      if(failed(ec))return;
      if(!socket.got_text()){done=true;return;}
      const auto received=input_clock_ms();
      auto raw=beast::buffers_to_string(buffer.data());buffer.consume(buffer.size());
      if(!consume(raw,received)){done=true;return;}
      last_message=Clock::now();read();
    });
  };
  beast::get_lowest_layer(socket).expires_after(full_state?250ms:1500ms);
  beast::get_lowest_layer(socket).async_connect(tcp::endpoint(asio::ip::address_v4::loopback(),static_cast<unsigned short>(port)),[&](Error ec){
    if(failed(ec))return;
    beast::get_lowest_layer(socket).expires_never();
    socket.async_handshake(host,route,[&](Error ec){
      if(failed(ec))return;
      if(subscription.empty()){read();return;}
      socket.text(true);socket.async_write(asio::buffer(subscription),[&](Error ec,size_t){
        if(!failed(ec))read();
      });
    });
  });
  while(!done&&!cancelled()){
    io.restart();io.run_for(100ms);if(io.stopped())break;
    if(full_state&&Clock::now()-last_message>=2s)break;
  }
  closing=true;
  Error ignored;
  beast::get_lowest_layer(socket).socket().cancel(ignored);
  beast::get_lowest_layer(socket).socket().close(ignored);
  io.restart();io.poll();io.stop();
}
}
void run_sc_session(int port,bool include_map,const std::function<bool()>& cancelled,
                    const TelemetryPublish& publish){
  ScTokens tokens;
  std::string subscription=R"(["status","osuIsRunning","gameMode","mapid","titleRoman","artistRoman","diffName","creator","mStars","maxCombo","backgroundImageLocation","acc","combo","currentMaxCombo","score","c300","c100","c50","geki","katsu","miss","sliderBreaks","isBreakTime","ppIfMapEndsNow","unstableRate","hitErrors","time","totaltime","currentBpm","mods"])";
  if(include_map){subscription.pop_back();subscription+=",\"mapTimingPoints\",\"mapStrains\"]";}
  run_local_websocket(port,"/tokens?bulkUpdates=MainPipeline,LiveTokens&updatesPerSecond=15",subscription,false,cancelled,
    [&](std::string_view raw,int64_t received){
      bool fresh=false;auto snapshot=tokens.apply(raw,&fresh);
      if(snapshot)snapshot->transport=TelemetryTransport::StreamCompanion;
      publish(std::move(snapshot),received,fresh);return true;
    });
  publish(std::nullopt,-1,false);
}
void run_tosu_session(int port,const std::function<bool()>& include_map,const std::function<bool()>& cancelled,
                      const TelemetryPublish& publish){
  run_local_websocket(port,"/websocket/v2","",true,cancelled,[&](std::string_view raw,int64_t received){
    auto next=parse_tosu(raw,include_map());
    if(!next)return false;
    next->transport=TelemetryTransport::WebSocket;
    publish(std::move(next),received,true);return true;
  });
  publish(std::nullopt,-1,false);
}
}
