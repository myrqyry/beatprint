#pragma once
#include <obs.h>
#include <QByteArray>
#include <QString>
#include <vector>
class QWidget;
namespace jkps {
enum class SkinPart : unsigned {
  None=0, Layout=1, Appearance=2, Effects=4, Panels=8, Artwork=16, All=31
};
constexpr SkinPart operator|(SkinPart a,SkinPart b){return SkinPart(unsigned(a)|unsigned(b));}
constexpr bool includes(SkinPart parts,SkinPart part){return (unsigned(parts)&unsigned(part))!=0;}
constexpr size_t max_skin_bytes=24*1024*1024;
QByteArray export_skin(obs_data_t* settings,QString& error);
bool import_skin(const QByteArray& bytes,const QString& asset_directory,obs_data_t* target,QString& error,SkinPart parts=SkinPart::All);
struct LibrarySkin {QString name;bool favorite=false;};
constexpr int max_library_skins=128;
std::vector<LibrarySkin> list_library_skins(const QString& directory);
QByteArray read_library_skin(const QString& directory,const QString& name,QString& error);
bool save_library_skin(const QString& directory,const QString& name,const QByteArray& bytes,QString& error);
bool set_library_favorite(const QString& directory,const QString& name,bool favorite,QString& error);
SkinPart choose_skin_parts(QWidget* parent);
bool skin_dialog(obs_source_t* source,bool importing,const char* asset_directory);
}
