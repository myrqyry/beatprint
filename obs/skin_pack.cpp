#include "skin_pack.hpp"
#include "svg_settings.hpp"
#include "layout.hpp"
#include <QApplication>
#include <QFileInfo>
#include <QFileDialog>
#include <QMessageBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QCryptographicHash>
#include <QSaveFile>
#include <QDir>
#include <QLockFile>
#include <QThread>
#include <QDialog>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QLabel>
#include <QVBoxLayout>
#include <QPushButton>
#include <cstdio>
#include <map>
#include <set>
namespace jkps {
namespace {
constexpr const char* strings[]={"keys","positions","key_colors","style","font","trail_direction","animation","trail_fx","companion_deck"};
constexpr const char* booleans[]={"stats","counts","show_keys","graph","rhythm","rhythm_holds","trail_fade"};
constexpr const char* integers[]={"columns","key_width","key_height","trail_height","trail_ms","gap","radius","idle","active","ink","background","graph_height","graph_seconds","graph_color","release_ms","animation_ms","animation_strength","trail_strength","trail_density","key_font_size","rhythm_seconds","rhythm_row","reference_bpm","subdivision"};
bool known(const QString& key,const auto& names){
  for(auto* name:names)if(key==QLatin1String(name))return true;
  return false;
}
SkinPart category(const QString& key){
  constexpr const char* layout[]={"keys","positions","columns","key_width","key_height","gap","trail_height","companion_deck"};
  constexpr const char* appearance[]={"key_colors","style","font","radius","idle","active","ink","background","graph_color","key_font_size"};
  constexpr const char* effects[]={"trail_direction","animation","trail_fx","trail_fade","trail_ms","release_ms","animation_ms","animation_strength","trail_strength","trail_density"};
  constexpr const char* panels[]={"stats","counts","show_keys","graph","rhythm","rhythm_holds","graph_height","graph_seconds","rhythm_seconds","rhythm_row","reference_bpm","subdivision"};
  if(known(key,layout))return SkinPart::Layout;
  if(known(key,appearance))return SkinPart::Appearance;
  if(known(key,effects))return SkinPart::Effects;
  if(known(key,panels))return SkinPart::Panels;
  return SkinPart::None;
}
std::optional<size_t> lane_index(const std::vector<Binding>& bindings,const std::string& name){
  const auto key=lower(name);
  auto it=std::find_if(bindings.begin(),bindings.end(),[&](auto& b){return lower(b.name)==key;});
  if(it==bindings.end())return {};
  return size_t(it-bindings.begin());
}
std::string serialize_colors(const std::vector<std::optional<uint32_t>>& colors){
  std::string out;
  for(size_t i=0;i<colors.size();++i){
    if(i)out+=',';
    if(colors[i]){
      auto c=*colors[i];char buf[10];
      std::snprintf(buf,sizeof buf,"#%02x%02x%02x%02x",c&255,(c>>8)&255,(c>>16)&255,c>>24);out+=buf;
    }
  }
  return out;
}
bool fail(QString& error,const QString& why){error=why;return false;}
QByteArray hash_bytes(const QByteArray& bytes){return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();}
bool save_bytes(const QString& path,const QByteArray& bytes){
  QSaveFile f(path);
  return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size() && f.commit();
}
}
QByteArray export_skin(obs_data_t* settings,QString& error){
  error.clear();QJsonObject visual;
  // Include only explicitly supported presentation settings, even if other fields exist.
  auto effective=QJsonDocument::fromJson(QByteArray(obs_data_get_json_with_defaults(settings))).object();
  for(auto* key:strings)if(effective.contains(key))visual.insert(key,effective.value(key));
  for(auto* key:booleans)if(effective.contains(key))visual.insert(key,effective.value(key));
  for(auto* key:integers)if(effective.contains(key))visual.insert(key,effective.value(key));
  auto bindings=parse_bindings(obs_data_get_string(settings,"keys"));
  auto specs=read_svg_settings(settings,bindings);
  QJsonObject assets;QJsonArray art;size_t total=0;
  std::map<std::string,QString> paths;
  auto embed=[&](const std::string& path)->QString{
    if(path.empty())return {};
    if(auto it=paths.find(path);it!=paths.end())return it->second;
    auto raw=read_regular_file(path,512*1024);
    if(!raster_svg(raw,64,64)){error="Missing or invalid SVG: "+QString::fromStdString(path);return {};}
    QByteArray bytes(reinterpret_cast<const char*>(raw.data()),qsizetype(raw.size()));
    auto id=QString::fromLatin1(hash_bytes(bytes));
    if(!assets.contains(id)){
      total+=raw.size();
      if(total>16*1024*1024){error="Embedded artwork exceeds 16 MiB.";return {};}
      assets.insert(id,QString::fromLatin1(bytes.toBase64()));
    }
    paths.emplace(path,id);return id;
  };
  for(size_t i=0;i<specs.size();++i){
    const auto& spec=specs[i];if(spec.empty())continue;
    auto idle=embed(spec.idle),pressed=embed(spec.pressed);
    if(!error.isEmpty())return {};
    art.append(QJsonObject{{"input",QString::fromStdString(bindings[i].name)},{"idle",idle},{"pressed",pressed},
      {"replace",spec.replace},{"tint",spec.tint},{"label",spec.label}});
  }
  auto out=QJsonDocument(QJsonObject{{"format","JKPS Skin"},{"version",1},{"settings",visual},{"artwork",art},{"assets",assets}}).toJson();
  if(size_t(out.size())>max_skin_bytes){error="Skin file is too large.";return {};}
  return out;
}
bool import_skin(const QByteArray& bytes,const QString& asset_directory,obs_data_t* target,QString& error,SkinPart parts){
  error.clear();
  if(!target||!unsigned(parts)||(unsigned(parts)&~unsigned(SkinPart::All)))return fail(error,"No valid skin categories selected.");
  if(bytes.isEmpty()||size_t(bytes.size())>max_skin_bytes)return fail(error,"Skin is empty or too large.");
  QJsonParseError parse_error;
  auto doc=QJsonDocument::fromJson(bytes,&parse_error);
  auto root=doc.object();
  if(parse_error.error!=QJsonParseError::NoError || root.value("format")!="JKPS Skin" || root.value("version")!=1 ||
     !root.value("settings").isObject()||!root.value("artwork").isArray()||!root.value("assets").isObject())
    return fail(error,"Invalid or unsupported Beatprint skin format.");
  auto visual=root.value("settings").toObject();
  for(auto it=visual.begin();it!=visual.end();++it){
    auto key=it.key();auto value=it.value();
    if(known(key,strings)){
      if(!value.isString()||value.toString().size()>4096)return fail(error,"Invalid text setting: "+key);
    }else if(known(key,booleans)){
      if(!value.isBool())return fail(error,"Invalid boolean setting: "+key);
    }else if(known(key,integers)){
      if(!value.isDouble()||std::floor(value.toDouble())!=value.toDouble()||value.toDouble()<0||value.toDouble()>4294967295.)
        return fail(error,"Invalid numeric setting: "+key);
    }else return fail(error,"Unsupported setting: "+key);
    if(category(key)==SkinPart::None)return fail(error,"Unclassified skin setting: "+key);
  }
  if(!visual.value("keys").isString())return fail(error,"Skin has no input bindings.");
  auto bindings=parse_bindings(visual.value("keys").toString().toStdString());
  if(bindings.empty()&&!trim(visual.value("keys").toString().toStdString()).empty())return fail(error,"Skin has no valid input bindings.");
  auto positions=visual.value("positions").toString().toStdString();
  if(make_layout(bindings.size(),std::clamp(visual.value("columns").toInt(4),1,16),positions).invalid)
    return fail(error,"Skin has invalid key positions.");
  auto assets=root.value("assets").toObject();auto art=root.value("artwork").toArray();
  if(assets.size()>64||art.size()>32)return fail(error,"Too many artwork entries.");
  std::map<QString,QByteArray> decoded;size_t total=0;
  for(auto it=assets.begin();it!=assets.end();++it){
    auto encoded=it.value().toString().toLatin1();
    if(!it.value().isString() || encoded.size()>700000)return fail(error,"Invalid artwork encoding.");
    auto result=QByteArray::fromBase64Encoding(encoded,QByteArray::AbortOnBase64DecodingErrors);
    if(!result || result.decoded.isEmpty()||result.decoded.size()>512*1024 || QString::fromLatin1(hash_bytes(result.decoded))!=it.key())
      return fail(error,"Artwork hash or size is invalid.");
    total+=size_t(result.decoded.size());if(total>16*1024*1024)return fail(error,"Embedded artwork exceeds 16 MiB.");
    std::vector<unsigned char> raw(result.decoded.begin(),result.decoded.end());
    if(!raster_svg(raw,64,64))return fail(error,"Invalid embedded SVG.");
    decoded.emplace(it.key(),std::move(result.decoded));
  }
  std::vector<SvgSpec> specs(bindings.size());std::set<size_t> seen;
  QDir dir(asset_directory);
  if(asset_directory.isEmpty()||!dir.isAbsolute())return fail(error,"Invalid asset cache directory.");
  std::vector<std::pair<QString,QString>> asset_ids(bindings.size());
  for(const auto& item:art){
    auto entry=item.toObject();
    if(!item.isObject()||!entry.value("input").isString()||!entry.value("idle").isString()||!entry.value("pressed").isString()||
       !entry.value("replace").isBool()||!entry.value("tint").isBool()||!entry.value("label").isBool())return fail(error,"Invalid key artwork entry.");
    auto name=lower(entry.value("input").toString().toStdString());
    auto it=std::find_if(bindings.begin(),bindings.end(),[&](auto& b){return lower(b.name)==name;});
    if(it==bindings.end())return fail(error,"Artwork refers to an unknown input.");
    auto i=size_t(it-bindings.begin());
    if(!seen.insert(i).second)return fail(error,"Duplicate input artwork.");
    auto path=[&](const QString& id)->std::optional<std::string>{
      if(id.isEmpty())return std::string{};
      if(!decoded.contains(id))return {};
      return dir.filePath(id+".svg").toStdString();
    };
    auto idle=path(entry.value("idle").toString()),pressed=path(entry.value("pressed").toString());
    if(!idle||!pressed)return fail(error,"Missing embedded SVG.");
    specs[i]={*idle,*pressed,entry.value("replace").toBool(),entry.value("tint").toBool(),entry.value("label").toBool()};
    asset_ids[i]={entry.value("idle").toString(),entry.value("pressed").toString()};
  }
  // Compose a patch against the existing lane identities. A layout-only
  // change remaps retained per-lane metadata instead of shifting it by index.
  const bool layout=includes(parts,SkinPart::Layout);
  const bool appearance=includes(parts,SkinPart::Appearance);
  const bool artwork=includes(parts,SkinPart::Artwork);
  auto existing=parse_bindings(obs_data_get_string(target,"keys"));
  const auto& final_bindings=layout?bindings:existing;
  QJsonObject selected;
  for(auto it=visual.begin();it!=visual.end();++it)
    if(includes(parts,category(it.key()))&&it.key()!="key_colors")selected.insert(it.key(),it.value());
  if(layout&&!visual.contains("positions"))selected.insert("positions","");
  auto old_colors=parse_colors(obs_data_get_string(target,"key_colors"));
  auto skin_colors=parse_colors(visual.value("key_colors").toString().toStdString());
  std::vector<std::optional<uint32_t>> colors(final_bindings.size());
  auto old_specs=read_svg_settings(target,existing);
  std::vector<SvgSpec> merged(final_bindings.size());
  std::set<QString> used;
  bool colors_matched=false,art_matched=false;
  for(size_t i=0;i<final_bindings.size();++i){
    const auto old=lane_index(existing,final_bindings[i].name);
    const auto incoming=lane_index(bindings,final_bindings[i].name);
    if(old){
      if(*old<old_colors.size())colors[i]=old_colors[*old];
      merged[i]=old_specs[*old];
    }
    if(appearance&&visual.contains("key_colors")&&incoming&&*incoming<skin_colors.size()){
      colors[i]=skin_colors[*incoming];colors_matched=true;
    }
    // With the layout selected, the skin owns all artwork assignments.
    // Otherwise merge only explicitly supplied artwork for matching names.
    if(artwork&&incoming&&(layout||seen.contains(*incoming))){
      merged[i]=specs[*incoming];art_matched=true;
      const auto& ids=asset_ids[*incoming];
      if(!ids.first.isEmpty())used.insert(ids.first);
      if(!ids.second.isEmpty())used.insert(ids.second);
    }
  }
  if(layout||colors_matched)selected.insert("key_colors",QString::fromStdString(serialize_colors(colors)));
  if(!used.empty()&&!dir.mkpath("."))return fail(error,"Could not create asset cache.");
  for(const auto& id:used)if(!save_bytes(dir.filePath(id+".svg"),decoded.at(id)))return fail(error,"Could not save embedded artwork.");
  // Validate everything and stage only selected assets before touching settings.
  auto json=QJsonDocument(selected).toJson(QJsonDocument::Compact);
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> patch(obs_data_create_from_json(json.constData()),obs_data_release);
  if(!patch)return fail(error,"Could not decode settings.");
  if(layout||art_matched)write_svg_settings(patch.get(),final_bindings,merged);
  obs_data_apply(target,patch.get());return true;
}
namespace {
bool valid_library_name(const QString& name){
  return !name.isEmpty()&&name.size()<=80&&name==name.trimmed()&&name!="."&&name!=".."&&
    !name.startsWith('.')&&std::none_of(name.begin(),name.end(),[](QChar c){return c=='/'||c=='\\'||c.isNull()||c.category()==QChar::Other_Control;});
}
QString library_path(const QString& directory,const QString& name){
  return QDir(directory).filePath(name+".jkps-skin");
}
QString favorite_path(const QString& directory,const QString& name){
  return QDir(directory).filePath(name+".jkps-skin.favorite");
}
bool library_entry(const QFileInfo& f){return f.isFile()&&!f.isSymLink()&&f.size()>0&&f.size()<=qint64(max_skin_bytes);}
}
std::vector<LibrarySkin> list_library_skins(const QString& directory){
  std::vector<LibrarySkin> out;
  if(!QDir::isAbsolutePath(directory))return out;
  QDir dir(directory);
  for(const auto& f:dir.entryInfoList({"*.jkps-skin"},QDir::Files|QDir::NoSymLinks,QDir::Name|QDir::IgnoreCase)){
    auto name=f.completeBaseName();
    if(!valid_library_name(name)||!library_entry(f))continue;
    QFileInfo mark(favorite_path(directory,name));
    out.push_back({name,mark.isFile()&&!mark.isSymLink()});
  }
  std::stable_sort(out.begin(),out.end(),[](auto& a,auto& b){return a.favorite!=b.favorite?a.favorite>b.favorite:a.name.compare(b.name,Qt::CaseInsensitive)<0;});
  if(out.size()>max_library_skins)out.resize(max_library_skins);
  return out;
}
QByteArray read_library_skin(const QString& directory,const QString& name,QString& error){
  error.clear();
  if(!QDir::isAbsolutePath(directory)||!valid_library_name(name)){error="Invalid skin library entry.";return {};}
  auto path=library_path(directory,name);
  if(!library_entry(QFileInfo(path))){error="Skin file is missing, invalid or too large.";return {};}
  auto raw=read_regular_file(path.toStdString(),max_skin_bytes);
  if(raw.empty()){error="Could not read skin file.";return {};}
  return QByteArray(reinterpret_cast<const char*>(raw.data()),qsizetype(raw.size()));
}
bool save_library_skin(const QString& directory,const QString& name,const QByteArray& bytes,QString& error){
  error.clear();
  if(!QDir::isAbsolutePath(directory)||!valid_library_name(name))return fail(error,"Use a name of 1–80 characters without path separators.");
  // Full validation, with no selected artwork extraction.
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> scratch(obs_data_create(),obs_data_release);
  if(!import_skin(bytes,directory,scratch.get(),error,SkinPart::Appearance))return false;
  QDir dir(directory);
  if(!dir.mkpath("."))return fail(error,"Could not create skin library.");
  QLockFile lock(dir.filePath(".library.lock"));
  if(!lock.tryLock(0))return fail(error,"Skin library is busy.");
  QFileInfo existing(library_path(directory,name));
  if(existing.exists()||existing.isSymLink())return fail(error,"A skin with that name already exists.");
  if(list_library_skins(directory).size()>=max_library_skins)return fail(error,"Skin library is full (128 entries).");
  if(!save_bytes(existing.absoluteFilePath(),bytes))return fail(error,"Could not save library skin.");
  return true;
}
bool set_library_favorite(const QString& directory,const QString& name,bool favorite,QString& error){
  error.clear();
  if(!QDir::isAbsolutePath(directory)||!valid_library_name(name)||!library_entry(QFileInfo(library_path(directory,name))))return fail(error,"Skin is unavailable.");
  QLockFile lock(QDir(directory).filePath(".library.lock"));
  if(!lock.tryLock(0))return fail(error,"Skin library is busy.");
  auto path=favorite_path(directory,name);QFileInfo mark(path);
  if(mark.isSymLink())return fail(error,"Invalid favorite marker.");
  if(favorite){if(!save_bytes(path,"1"))return fail(error,"Could not save favorite.");}
  else if(mark.exists()&&!QFile::remove(path))return fail(error,"Could not clear favorite.");
  return true;
}
SkinPart choose_skin_parts(QWidget* parent){
  QDialog dialog(parent);dialog.setObjectName("jkpsSkinParts");dialog.setWindowTitle("Choose skin components");
  auto* root=new QVBoxLayout(&dialog);
  auto* intro=new QLabel("Choose what to copy into this source. Existing bindings, device settings and panel visibility are preserved by default.");intro->setWordWrap(true);root->addWidget(intro);
  struct Choice{SkinPart part;const char* name;const char* title;bool initial;};
  constexpr Choice choices[]={
    {SkinPart::Appearance,"jkpsSkinAppearance","Appearance — colors, font, keycap style",true},
    {SkinPart::Effects,"jkpsSkinEffects","Effects — trails, animation and release timing",true},
    {SkinPart::Artwork,"jkpsSkinArtwork","SVG artwork — match existing input names",true},
    {SkinPart::Layout,"jkpsSkinLayout","Layout and bindings — replace keys, labels and geometry",false},
    {SkinPart::Panels,"jkpsSkinPanels","Panels — statistics, graph and rhythm settings",false}
  };
  std::vector<QCheckBox*> boxes;
  for(auto& c:choices){
    auto* box=new QCheckBox(c.title);box->setObjectName(c.name);box->setChecked(c.initial);root->addWidget(box);boxes.push_back(box);
  }
  auto* note=new QLabel("Unmatched per-key colors and artwork stay unchanged when keeping the layout. Importing layout and artwork together replaces the artwork assignments. Device paths, controller settings and telemetry connections are never imported.");
  note->setWordWrap(true);root->addWidget(note);
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText("Import selected");
  root->addWidget(buttons);
  auto enabled=[&]{buttons->button(QDialogButtonBox::Ok)->setEnabled(std::any_of(boxes.begin(),boxes.end(),[](auto* b){return b->isChecked();}));};
  for(auto* box:boxes)QObject::connect(box,&QCheckBox::toggled,&dialog,enabled);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  dialog.resize(510,300);
  if(dialog.exec()!=QDialog::Accepted)return SkinPart::None;
  SkinPart parts=SkinPart::None;
  for(size_t i=0;i<boxes.size();++i)if(boxes[i]->isChecked())parts=parts|choices[i].part;
  return parts;
}
bool skin_dialog(obs_source_t* source,bool importing,const char* asset_directory){
  auto* app=qobject_cast<QApplication*>(QCoreApplication::instance());
  if(!source||!app||QThread::currentThread()!=app->thread())return false;
  std::unique_ptr<obs_source_t,decltype(&obs_source_release)> hold(obs_source_get_ref(source),obs_source_release);
  if(!hold)return false;
  auto* parent=QApplication::activeWindow();
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> settings(obs_source_get_settings(hold.get()),obs_data_release);
  if(!settings || obs_source_removed(hold.get()))return false;
  const std::string original=obs_data_get_json_with_defaults(settings.get());
  const auto previous=QString::fromUtf8(obs_data_get_string(settings.get(),importing?"skin_import_path":"skin_export_path"));
  auto path=importing?QFileDialog::getOpenFileName(parent,"Import Beatprint skin",previous,"Beatprint skins (*.jkps-skin);;JSON (*.json)"):
    QFileDialog::getSaveFileName(parent,"Export Beatprint skin",previous,"Beatprint skins (*.jkps-skin)",nullptr,QFileDialog::DontConfirmOverwrite);
  if(path.isEmpty()||obs_source_removed(hold.get()))return false;
  if(!importing&&QFileInfo(path).suffix().isEmpty())path+=".jkps-skin";
  if(!importing && QFileInfo::exists(path) &&
     QMessageBox::question(parent,"Export Beatprint skin","Replace the existing skin file?")!=QMessageBox::Yes)return false;
  if(obs_source_removed(hold.get()))return false;
  QString error;
  if(importing){
    auto raw=read_regular_file(path.toStdString(),max_skin_bytes);
    QByteArray bytes(reinterpret_cast<const char*>(raw.data()),qsizetype(raw.size()));
    auto parts=choose_skin_parts(parent);
    if(parts==SkinPart::None||obs_source_removed(hold.get()))return false;
    // Modal dialogs can run other events. Refuse to overwrite a source
    // edited while the import picker was open.
    auto* fresh=obs_source_get_settings(hold.get());
    if(!fresh)return false;
    settings.reset(fresh);
    if(original!=obs_data_get_json_with_defaults(settings.get())){
      QMessageBox::warning(parent,"Beatprint skin","The source changed while the import dialog was open. Reopen Import skin to apply to its current settings.");
      return false;
    }
    if(import_skin(bytes,QString::fromUtf8(asset_directory?asset_directory:""),settings.get(),error,parts)){
      obs_source_update(hold.get(),nullptr);return true;
    }
  }else{
    auto bytes=export_skin(settings.get(),error);
    if(!bytes.isEmpty()){
      if(save_bytes(path,bytes))return false;
      error="Could not write skin file.";
    }
  }
  blog(LOG_WARNING,"[jkps-overlay] Skin operation failed: %s",error.toUtf8().constData());
  QMessageBox::warning(parent,"Beatprint skin",error.isEmpty()?"Could not read skin file.":error);return false;
}
}
