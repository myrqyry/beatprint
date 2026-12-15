#include "character_recipe.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>
namespace jkps {
namespace {
constexpr auto max_recipe=16384;
QString hex(uint32_t c){
  if(!c)return "inherit";
  return QString("#%1%2%3").arg(c&255,2,16,QChar('0')).arg((c>>8)&255,2,16,QChar('0')).arg((c>>16)&255,2,16,QChar('0'));
}
std::optional<uint32_t> color(QJsonValue v,bool inherit=false,bool alpha=false){
  if(!v.isString())return {};
  const auto s=v.toString();
  if(inherit&&s=="inherit")return 0u;
  if((s.size()!=7&&(!alpha||s.size()!=9))||!s.startsWith('#'))return {};
  for(int i=1;i<s.size();++i)if(!QString("0123456789abcdefABCDEF").contains(s[i]))return {};
  bool ok=false;auto rgb=s.mid(1,6).toUInt(&ok,16);
  if(!ok)return {};
  return 0xff000000u|((rgb&255)<<16)|(rgb&0xff00)|((rgb>>16)&255);
}
bool number(QJsonObject j,const char* k,double& dst,double lo,double hi){
  auto v=j.value(k);
  if(!v.isDouble())return false;
  auto x=v.toDouble();
  if(!std::isfinite(x)||x<lo||x>hi)return false;
  dst=x;return true;
}
bool integer(QJsonObject j,const char* k,int& dst,int hi){
  double n=0;if(!number(j,k,n,0,hi)||std::floor(n)!=n)return false;
  dst=int(n);return true;
}
bool name_ok(QString s){return !s.trimmed().isEmpty()&&s.size()<=80;}
}
QByteArray encode_recipe(const CharacterRecipe& r){
  const auto& c=r.character;
  QJsonObject j{{"format","jkps-character"},{"version",1},{"name",r.name},
    {"species",int(c.species)},{"marking",int(c.marking)},{"accessory",int(c.accessory)},
    {"coat",hex(c.coat)},{"eyes",hex(c.eyes)},{"accent",hex(c.accent)},
    {"body",hex(c.body)},{"ear",hex(c.ear)},{"paw",hex(c.paw)},{"tail",hex(c.tail)},{"belly",hex(c.belly)},
    {"headWidth",c.head_width},{"earSize",c.ear_size},{"bodyWidth",c.body_width},{"pawSize",c.paw_size},{"tailSize",c.tail_size},
    {"accessoryX",c.accessory_x},{"accessoryY",c.accessory_y},{"accessoryScale",c.accessory_scale},{"accessoryRotation",c.accessory_rotation}};
  return QJsonDocument(j).toJson(QJsonDocument::Compact);
}
std::optional<CharacterRecipe> decode_recipe(const QByteArray& bytes){
  if(bytes.size()>max_recipe)return {};
  auto j=QJsonDocument::fromJson(bytes).object();
  if(j.value("format")!="jkps-character"||j.value("version")!=QJsonValue(1))return {};
  CharacterRecipe r;r.name=j.value("name").toString();
  if(!name_ok(r.name))return {};
  auto& c=r.character;int species,mark,accessory;
  if(!integer(j,"species",species,6)||!integer(j,"marking",mark,3)||!integer(j,"accessory",accessory,3))return {};
  c.species=Species(species);c.marking=Marking(mark);c.accessory=Accessory(accessory);
  for(auto [key,dst]:{std::pair{"coat",&c.coat},{"eyes",&c.eyes},{"accent",&c.accent},{"body",&c.body},{"ear",&c.ear},{"paw",&c.paw},{"tail",&c.tail},{"belly",&c.belly}}){
    auto v=color(j.value(key),dst!=&c.coat&&dst!=&c.eyes&&dst!=&c.accent);
    if(!v)return {};
    *dst=*v;
  }
  if(!number(j,"headWidth",c.head_width,.8,1.2)||!number(j,"earSize",c.ear_size,.7,1.15)||
     !number(j,"bodyWidth",c.body_width,.75,1.3)||!number(j,"pawSize",c.paw_size,.75,1.3)||
     !number(j,"tailSize",c.tail_size,.65,1.3)||!number(j,"accessoryX",c.accessory_x,-40,40)||
     !number(j,"accessoryY",c.accessory_y,-30,30)||!number(j,"accessoryScale",c.accessory_scale,.5,1.3)||
     !number(j,"accessoryRotation",c.accessory_rotation,-45,45))return {};
  return r;
}
std::optional<CharacterRecipe> import_kurocat_palette(const QByteArray& bytes){
  if(bytes.size()>2*1024*1024)return {};
  const auto j=QJsonDocument::fromJson(bytes).object();
  if(j.value("formatVersion")!=QJsonValue(1))return {};
  CharacterRecipe r;r.name=j.value("name").toString().trimmed();
  if(!name_ok(r.name))return {};
  const auto pal=j.value("palette").toObject();
  auto base=color(pal.value("body"),false,true);
  if(!base)return {};
  auto& c=r.character;c.coat=*base;c.body=*base;
  for(auto [key,dst]:{std::pair{"headBody",&c.coat},{"iris",&c.eyes},{"earInner",&c.ear},{"paws",&c.paw},{"tail",&c.tail},{"belly",&c.belly},{"nose",&c.accent}}){
    if(!pal.contains(key)||pal.value(key).isNull())continue;
    auto v=color(pal.value(key),false,true);if(!v)return {};
    *dst=*v;
  }
  return r;
}
std::optional<KeyboardPalette> import_kurokb_palette(const QByteArray& bytes){
  if(bytes.size()>128*1024)return {};
  const auto j=QJsonDocument::fromJson(bytes).object();
  if(j.value("formatVersion")!=QJsonValue(1)||!j.value("colors").isObject())return {};
  const auto pal=j.value("colors").toObject();
  auto idle=color(pal.value("key"),false,true),active=color(pal.value("accent"),false,true);
  if(!idle||!active)return {};
  auto with_alpha=[&](uint32_t c,const char* key){
    auto hex=pal.value(key).toString();
    return hex.size()==9?(c&0xffffffu)|(hex.right(2).toUInt(nullptr,16)<<24):c;
  };
  if(pal.contains("darkText")&&!pal.value("darkText").isBool())return {};
  return KeyboardPalette{with_alpha(*idle,"key"),with_alpha(*active,"accent"),pal.value("darkText").toBool(true)?0xff202020u:0xfff6f4f4u};
}
}
