#include "skin_pack.hpp"
#include "svg_settings.hpp"
#include <QTemporaryDir>
#include <QFile>
#include <QFileInfo>
#include "layout.hpp"
#include <QJsonDocument>
#include <QJsonObject>
#include <iostream>
#include <stdexcept>
using namespace jkps;
void check(bool b,const char* m){if(!b)throw std::runtime_error(m);}
int main(){
  QTemporaryDir dir;check(dir.isValid(),"temp directory");
  auto input=obs_data_create(),output=obs_data_create();
  obs_data_set_string(input,"keys","z:Z,x:X");obs_data_set_string(input,"positions","0:0,1:0");
  obs_data_set_string(input,"key_colors","#ff0000,#00ff00");obs_data_set_int(input,"active",0xff00ff00);obs_data_set_int(input,"key_width",100);obs_data_set_bool(input,"rhythm_holds",true);obs_data_set_string(input,"animation","punch");obs_data_set_string(input,"trail_fx","ghost");obs_data_set_string(input,"companion_deck","drums");obs_data_set_int(input,"trail_density",7);obs_data_set_int(input,"animation_strength",65);obs_data_set_int(input,"trail_strength",85);
  obs_data_set_string(input,"input_backend","evdev");obs_data_set_string(input,"keyboard_path","/dev/input/by-id/private-keyboard");obs_data_set_string(input,"mouse_path","/dev/input/by-id/private-mouse");
  obs_data_set_string(input,"pad_path","/dev/input/by-id/private-controller");obs_data_set_string(input,"tablet_path","/dev/input/private");obs_data_set_int(input,"tosu_port",9999);
  const auto asset=dir.filePath("original.svg");QFile file(asset);check(file.open(QIODevice::WriteOnly),"fixture SVG");
  file.write("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 10 10'><circle cx='5' cy='5' r='5' fill='red'/></svg>");file.close();
  std::vector<SvgSpec> specs(2);specs[0].idle=asset.toStdString();specs[0].pressed=asset.toStdString();specs[0].replace=true;
  write_svg_settings(input,parse_bindings("z:Z,x:X"),specs);
  QString error;auto pack=export_skin(input,error);check(!pack.isEmpty(),"create skin pack");
  check(!pack.contains(asset.toUtf8())&&!pack.contains("/dev/input/private")&&!pack.contains("input_backend")&&!pack.contains("private-keyboard")&&!pack.contains("private-mouse")&&!pack.contains("pad_path")&&!pack.contains("private-controller")&&!pack.contains("tosu_port"),"portable no local hardware or artwork path");
  QFile::remove(asset);
  auto cache=dir.filePath("cache");obs_data_set_int(output,"tosu_port",24050);
  check(import_skin(pack,cache,output,error),"import after original artwork removed");
  check(obs_data_get_bool(output,"rhythm_holds") && obs_data_get_int(output,"key_width")==100 && std::string(obs_data_get_string(output,"animation"))=="punch" && std::string(obs_data_get_string(output,"trail_fx"))=="ghost" && std::string(obs_data_get_string(output,"companion_deck"))=="drums" && obs_data_get_int(output,"trail_density")==7 && obs_data_get_int(output,"animation_strength")==65 && obs_data_get_int(output,"trail_strength")==85 && obs_data_get_int(output,"tosu_port")==24050,"appearance round trip and hardware unaffected");
  auto art=read_svg_settings(output,parse_bindings("z:Z,x:X"));
  check(art[0].idle==art[0].pressed && art[0].replace && load_svg(art[0].idle,100,100),"embedded SVG restored and deduplicated");
  // Selective imports must never associate accents or SVGs by lane index.
  auto* partial=obs_data_create();
  obs_data_set_string(partial,"keys","x:Custom X,q:Q,z:Custom Z");
  obs_data_set_string(partial,"positions","0:0,1:0,2:0");
  obs_data_set_string(partial,"key_colors","#112233,#445566,#778899");
  obs_data_set_int(partial,"key_width",77);obs_data_set_int(partial,"active",12);
  obs_data_set_string(partial,"input_backend","off");obs_data_set_string(partial,"keyboard_path","/dev/input/by-id/local-keyboard");obs_data_set_int(partial,"pad_index",9);obs_data_set_string(partial,"pad_path","/dev/input/by-path/local-controller");obs_data_set_string(partial,"animation","bounce");
  obs_data_set_bool(partial,"rhythm_holds",false);
  auto prior_bindings=parse_bindings(obs_data_get_string(partial,"keys"));
  std::vector<SvgSpec> prior(3);prior[0].idle="/existing/x.svg";prior[1].idle="/existing/q.svg";prior[2].idle="/existing/z.svg";
  write_svg_settings(partial,prior_bindings,prior);
  auto partial_cache=dir.filePath("partial");
  check(import_skin(pack,partial_cache,partial,error,SkinPart::Appearance),"appearance-only import");
  check(std::string(obs_data_get_string(partial,"keys"))=="x:Custom X,q:Q,z:Custom Z"&&
        std::string(obs_data_get_string(partial,"positions"))=="0:0,1:0,2:0"&&obs_data_get_int(partial,"key_width")==77,"preserve input geometry");
  check(parse_colors(obs_data_get_string(partial,"key_colors"))==parse_colors("#00ff00,#445566,#ff0000"),"matched accents remap by name");
  check(obs_data_get_int(partial,"active")==0xff00ff00&&std::string(obs_data_get_string(partial,"animation"))=="bounce"&&!obs_data_get_bool(partial,"rhythm_holds"),"only chosen appearance settings");
  check(!QFileInfo::exists(partial_cache)&&read_svg_settings(partial,prior_bindings)==prior,"no artwork writes when excluded");
  check(import_skin(pack,partial_cache,partial,error,SkinPart::Artwork),"artwork-only import");
  auto mapped=read_svg_settings(partial,prior_bindings);
  check(mapped[0].idle==prior[0].idle&&mapped[1].idle==prior[1].idle&&mapped[2].idle!=prior[2].idle&&load_svg(mapped[2].idle,64,64),"only explicit matching artwork assignments imported");
  check(import_skin(pack,partial_cache,partial,error,SkinPart::Effects|SkinPart::Panels),"effects and panels");
  check(std::string(obs_data_get_string(partial,"animation"))=="punch"&&obs_data_get_bool(partial,"rhythm_holds"),"chosen effects and panels applied");
  check(import_skin(pack,partial_cache,partial,error,SkinPart::Layout),"layout-only import");
  auto new_bindings=parse_bindings(obs_data_get_string(partial,"keys"));
  check(new_bindings==parse_bindings("z:Z,x:X")&&obs_data_get_int(partial,"key_width")==100&&obs_data_get_int(partial,"pad_index")==9&&std::string(obs_data_get_string(partial,"pad_path"))=="/dev/input/by-path/local-controller"&&std::string(obs_data_get_string(partial,"input_backend"))=="off"&&std::string(obs_data_get_string(partial,"keyboard_path"))=="/dev/input/by-id/local-keyboard","explicit layout applies without devices");
  check(parse_colors(obs_data_get_string(partial,"key_colors"))==parse_colors("#ff0000,#00ff00"),"layout-only remaps existing accents by identity");
  auto remapped=read_svg_settings(partial,new_bindings);
  check(remapped[0]==mapped[2]&&remapped[1]==mapped[0],"layout-only retains matching existing SVG associations");
  auto before=std::string(obs_data_get_json(partial));
  check(!import_skin(pack,partial_cache,partial,error,SkinPart::None)&&std::string(obs_data_get_json(partial))==before,"empty selection no mutation");
  obs_data_release(partial);
  auto broken=QJsonDocument::fromJson(pack).object();broken["version"]=99;
  check(!import_skin(QJsonDocument(broken).toJson(),cache,output,error),"reject unsupported schema");
  broken=QJsonDocument::fromJson(pack).object();auto settings=broken["settings"].toObject();settings["key_width"]="wrong";broken["settings"]=settings;
  check(!import_skin(QJsonDocument(broken).toJson(),cache,output,error)&&obs_data_get_int(output,"key_width")==100,"reject malformed settings atomically");
  auto library=dir.filePath("library");
  check(save_library_skin(library,"My skin",pack,error),"save validated library entry");
  check(!save_library_skin(library,"My skin",pack,error),"do not overwrite existing skin");
  check(!save_library_skin(library,"../escape",pack,error),"reject traversal name");
  check(!save_library_skin(library,"Broken",QByteArray("{}"),error),"reject malformed library pack");
  check(!save_library_skin(library,"bad/name",pack,error),"reject nested name");
  auto entries=list_library_skins(library);
  check(entries.size()==1&&entries[0].name=="My skin"&&!entries[0].favorite,"list local skins");
  check(set_library_favorite(library,"My skin",true,error),"favorite persisted");
  entries=list_library_skins(library);
  check(entries.size()==1&&entries[0].favorite,"favorite visible on reopen");
  check(read_library_skin(library,"My skin",error)==pack,"portable bytes preserved");
  check(!set_library_favorite(library,"Missing",true,error),"missing favorite rejected");
  check(set_library_favorite(library,"My skin",false,error)&&!list_library_skins(library)[0].favorite,"unfavorite");
  check(QFile::link(cache+"/missing.svg",library+"/Link.jkps-skin"),"symlink fixture");
  check(list_library_skins(library).size()==1&&read_library_skin(library,"Link",error).isEmpty(),"ignore linked library files");
  check(!save_library_skin(library,"Link",pack,error),"do not overwrite dangling link");

  obs_data_release(input);obs_data_release(output);
  std::cout<<"portable skin roundtrip, embedded artwork, scope and validation PASS\n";
}
