#include <QApplication>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QListWidget>
#include <QTabWidget>
#include <QLabel>
#include <QDialogButtonBox>
#include <QImage>
#include <QIcon>
#include <QStandardPaths>
#include <QFileDialog>
#include <QInputDialog>
#include <QFontDialog>
#include <QClipboard>
#include <QDir>
#include <QDialog>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QTest>
#include <obs.h>
#include <obs-nix-platform.h>
#include <iostream>
#include <stdexcept>
#include <cmath>
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
QPoint grid_point(QWidget* canvas,int x,int y){
  double c=std::min((canvas->width()-16.)/16.,(canvas->height()-16.)/8.);
  return QPoint(qRound((canvas->width()-16*c)/2+(x+.5)*c),qRound((canvas->height()-8*c)/2+(y+.5)*c));
}
int main(int argc,char** argv){
  try{
    check(argc==3,"module and data paths");
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QTemporaryDir temp;check(temp.isValid(),"isolated test config and skin export directory");
    qputenv("XDG_DATA_HOME",temp.path().toUtf8());
    QApplication app(argc,argv);
    // The isolated Xvfb test must not walk the host's icon theme tree
    // or start file pickers in a populated build/home directory.
    const auto module_path=QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath();
    const auto data_path=QFileInfo(QString::fromLocal8Bit(argv[2])).absoluteFilePath();
    check(QDir::setCurrent(temp.path()),"isolated picker working directory");
    QIcon::setThemeSearchPaths({temp.path()});
    QIcon::setFallbackSearchPaths({temp.path()});
    QIcon::setThemeName("jkps-test-isolated");
    QIcon::setFallbackThemeName("jkps-test-isolated");
    obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
    check(obs_startup("en-US",temp.path().toUtf8().constData(),nullptr),"obs startup");
    obs_video_info v{};
    v.graphics_module="libobs-opengl";v.fps_num=60;v.fps_den=1;
    v.base_width=640;v.base_height=480;v.output_width=640;v.output_height=480;
    v.output_format=VIDEO_FORMAT_BGRA;v.colorspace=VIDEO_CS_SRGB;v.range=VIDEO_RANGE_FULL;v.scale_type=OBS_SCALE_BILINEAR;
    check(obs_reset_video(&v)==OBS_VIDEO_SUCCESS,"OBS OpenGL initialization");
    obs_module_t* module=nullptr;
    check(obs_open_module(&module,module_path.toUtf8().constData(),data_path.toUtf8().constData())==MODULE_SUCCESS && obs_init_module(module),"module registration");
    for (const auto& [id, expected] : {std::pair{"jkps.key-overlay", "Beatprint Overlay"}, std::pair{"jkps.companion", "Beatprint Companion"}, std::pair{"jkps.linked-hud", "Beatprint Linked HUD"}}) {
      const char* label=obs_source_get_display_name(id);
      check(label && std::string(label)==expected,"Beatprint display name with legacy source ID");
    }
    // Property actions operate on the actual registered linked HUD, without
    // creating a parent or rewriting its selection.
    {
      auto* hud=obs_source_create("jkps.linked-hud","HUD setup guidance",nullptr,nullptr);
      check(hud,"unconfigured HUD");
      auto* props=obs_source_properties(hud);
      auto* list=obs_properties_get(props,"hud_link");
      auto* status=obs_properties_get(props,"hud_status");
      auto* refresh=obs_properties_get(props,"hud_refresh");
      check(list&&status&&refresh,"actionable HUD properties");
      auto has=[&](const char* value){return std::string(obs_property_description(status)).find(value)!=std::string::npos;};
      check(obs_property_list_item_count(list)==1&&has("Add a Beatprint Overlay"),"no parent guidance");
      auto* parent=obs_source_create("jkps.key-overlay","New HUD parent",nullptr,nullptr);
      check(parent,"new overlay created");
      const std::string id=obs_source_get_uuid(parent);
      auto* settings=obs_source_get_settings(hud);
      check(obs_property_button_clicked(refresh,hud),"refresh existing properties");
      check(obs_property_list_item_count(list)==2&&has("Choose"),"new parent discoverable");
      check(std::string(obs_data_get_string(settings,"hud_link")).empty(),"refresh never selects parent");
      obs_data_set_string(settings,"hud_link",id.c_str());
      obs_property_modified(list,settings);
      check(has("not visible"),"hidden parent guidance");
      obs_source_inc_showing(parent);
      check(obs_property_button_clicked(refresh,hud)&&has("is visible")&&!has("not visible"),"visible parent guidance");
      obs_source_set_name(parent,"Renamed HUD parent");
      check(obs_property_button_clicked(refresh,hud)&&std::string(obs_property_list_item_name(list,1))=="Renamed HUD parent","rename discovered by UUID");
      obs_source_dec_showing(parent);obs_source_remove(parent);obs_source_release(parent);
      check(obs_property_button_clicked(refresh,hud)&&has("no longer available"),"removed parent explicit");
      check(obs_property_list_item_count(list)==2&&std::string(obs_property_list_item_string(list,1))==id,"missing UUID retained");
      check(std::string(obs_data_get_string(settings,"hud_link"))==id,"draft UUID retained");
      obs_data_release(settings);obs_properties_destroy(props);obs_source_release(hud);
    }
    auto* d=obs_data_create();obs_data_set_string(d,"keys","z:Z,x:X");obs_data_set_string(d,"key_colors","#aabbccdd,");obs_data_set_bool(d,"stats",false);
    auto* source=obs_source_create("jkps.key-overlay","Editor smoke test",d,nullptr);obs_data_release(d);
    check(source!=nullptr,"source creation");
    obs_source_inc_showing(source);
    auto* props=obs_source_properties(source);auto* button=obs_properties_get(props,"visual_layout");
    check(button!=nullptr,"native properties editor action");
    bool operated=false;
    auto* gallery=obs_properties_get(props,"visual_gallery");
    check(gallery,"visual gallery property");
    auto baseline=[&]{
      auto* settings=obs_source_get_settings(source);
      std::string json=obs_data_get_json_with_defaults(settings);
      obs_data_release(settings);return json;
    };
    auto before_gallery=baseline();const auto original_gallery_json=before_gallery;
    auto browse=[&](int tab,const QString& id,bool apply){
      operated=false;
      QTimer::singleShot(120,[&,tab,id,apply]{
        auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog||dialog->objectName()!="jkpsVisualGallery"){if(dialog)dialog->reject();return;}
        auto* tabs=dialog->findChild<QTabWidget*>("jkpsGalleryTabs");
        auto* preview=dialog->findChild<QLabel*>("jkpsGalleryPreview");
        auto* buttons=dialog->findChild<QDialogButtonBox*>();
        if(!tabs||!preview||!buttons||tabs->count()!=4){dialog->reject();return;}
        tabs->setCurrentIndex(tab);
        auto* list=qobject_cast<QListWidget*>(tabs->currentWidget());
        const int counts[]={5,5,12,16};
        if(!list||list->count()!=counts[tab]){dialog->reject();return;}
        int row=-1;
        for(int i=0;i<list->count();++i){
          if(list->item(i)->icon().isNull()){dialog->reject();return;}
          if(list->item(i)->data(Qt::UserRole).toString()==id)row=i;
        }
        if(row<0){dialog->reject();return;}
        list->setCurrentRow(row);
        auto first=preview->pixmap().toImage();
        QTest::qWait(200);
        if(first.isNull()||preview->pixmap().toImage()==first||baseline()!=before_gallery){dialog->reject();return;}
        if(tab==3&&qEnvironmentVariableIsSet("JKPS_GALLERY_SCREENSHOT"))
          check(dialog->grab().save(qEnvironmentVariable("JKPS_GALLERY_SCREENSHOT")),"gallery screenshot");
        operated=true;
        if(apply)buttons->button(QDialogButtonBox::Ok)->click();else dialog->reject();
      });
      return obs_property_button_clicked(gallery,source);
    };
    check(!browse(2,"spring",false)&&operated&&baseline()==before_gallery,"gallery live preview and cancel");
    check(browse(3,"ribbon",true)&&operated,"gallery applies selected trail");
    auto* g=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(g,"trail_fx"))=="ribbon"&&std::string(obs_data_get_string(g,"keys"))=="z:Z,x:X"&&std::string(obs_data_get_string(g,"key_colors"))=="#aabbccdd,"&&std::string(obs_data_get_string(g,"animation"))=="none","gallery preserves unrelated settings");
    obs_data_release(g);
    before_gallery=baseline();
    check(!browse(3,"release_rings",false)&&operated&&baseline()==before_gallery,"release ring gallery previews and cancels");
    before_gallery=baseline();
    check(browse(0,"mint",true)&&operated,"gallery appearance preset apply");
    g=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(g,"style"))=="capsule"&&obs_data_get_int(g,"active")==0xff9bdcb0&&std::string(obs_data_get_string(g,"trail_fx"))=="ribbon"&&std::string(obs_data_get_string(g,"key_colors"))=="#aabbccdd,","gallery reuses preset semantics");
    obs_data_release(g);
    before_gallery=baseline();
    check(!browse(1,"taiko-drum",false)&&operated&&baseline()==before_gallery,"taiko drum gallery animates actual four-sector style without modifying source");
    check(browse(1,"outline",true)&&operated,"gallery key style apply");
    before_gallery=baseline();
    check(browse(2,"spring",true)&&operated,"gallery press motion apply");
    g=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(g,"style"))=="outline"&&std::string(obs_data_get_string(g,"animation"))=="spring"&&
          std::string(obs_data_get_string(g,"trail_fx"))=="ribbon"&&obs_data_get_int(g,"active")==0xff9bdcb0&&
          std::string(obs_data_get_string(g,"keys"))=="z:Z,x:X","all gallery categories apply independently");
    obs_data_release(g);
    auto* restore=obs_data_create_from_json(original_gallery_json.c_str());
    obs_source_update(source,restore);obs_data_release(restore);QTest::qWait(100);

    QTimer::singleShot(100,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if(!dialog || dialog->objectName()!="jkpsLayoutEditor"){if(dialog)dialog->reject();return;}
      auto* canvas=dialog->findChild<QWidget*>("jkpsLayoutCanvas");
      auto* width=dialog->findChild<QSpinBox*>("jkpsKeySpan");
      auto* label=dialog->findChild<QLineEdit*>("jkpsKeyLabel");
      if(!canvas || !width || !label){dialog->reject();return;}
      // Real Qt mouse events: move the first key down one row.
      auto start=grid_point(canvas,0,0),dest=grid_point(canvas,0,1);
      QTest::mousePress(canvas,Qt::LeftButton,Qt::NoModifier,start);
      QTest::mouseMove(canvas,dest);
      QTest::mouseRelease(canvas,Qt::LeftButton,Qt::NoModifier,dest);
      width->setValue(2);
      QTest::mouseClick(label,Qt::LeftButton);
      label->selectAll();label->insert("K1");
      // Try colliding with the other key; must leave the last valid position intact.
      start=grid_point(canvas,0,1);dest=grid_point(canvas,0,0);
      QTest::mousePress(canvas,Qt::LeftButton,Qt::NoModifier,start);
      QTest::mouseMove(canvas,dest);
      QTest::mouseRelease(canvas,Qt::LeftButton,Qt::NoModifier,dest);
      auto* artwork=dialog->findChild<QPushButton*>("jkpsKeyArtwork");
      if(!artwork){dialog->reject();return;}
      bool assigned=false;
      QTimer::singleShot(60,[&]{
        auto* art=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!art || art->objectName()!="jkpsSvgEditor"){if(art)art->reject();return;}
        auto* idle=art->findChild<QLineEdit*>("jkpsSvgIdle");
        auto* pressed=art->findChild<QLineEdit*>("jkpsSvgPressed");
        auto* mode=art->findChild<QComboBox*>("jkpsSvgMode");
        auto* tint=art->findChild<QCheckBox*>("jkpsSvgTint");
        if(idle && pressed && mode && tint){
          idle->setText(QString::fromUtf8(JKPS_TEST_ASSETS "/idle.svg"));
          pressed->setText(QString::fromUtf8(JKPS_TEST_ASSETS "/pressed.svg"));
          mode->setCurrentIndex(1);tint->setChecked(false);assigned=true;art->accept();
        }else art->reject();
      });
      QTest::mouseClick(artwork,Qt::LeftButton);
      operated=assigned;dialog->accept();
    });
    check(obs_property_button_clicked(button,source) && operated,"editor accepts and refreshes OBS properties");
    d=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(d,"positions"))=="0:1:2,1:0","drag, resize and reject collision serialized");
    check(std::string(obs_data_get_string(d,"keys"))=="z:K1,x:X","label saved");
    auto* art_array=obs_data_get_array(d,"svg_art");
    check(art_array && obs_data_array_count(art_array)==1,"one per-input SVG assignment saved");
    auto* art=obs_data_array_item(art_array,0);
    check(std::string(obs_data_get_string(art,"input"))=="z" &&
          std::string(obs_data_get_string(art,"idle"))==JKPS_TEST_ASSETS "/idle.svg" &&
          std::string(obs_data_get_string(art,"pressed"))==JKPS_TEST_ASSETS "/pressed.svg" &&
          obs_data_get_bool(art,"replace") && !obs_data_get_bool(art,"tint"),"SVG paths and modes persist by input name");
    obs_data_release(art);obs_data_array_release(art_array);
    obs_data_release(d);
    QTest::qWait(150);
    check(obs_source_get_width(source)==192 && obs_source_get_height(source)==442,"edited source geometry updated");
    operated=false;
    QTimer::singleShot(100,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if(!dialog)return;
      auto* reset=dialog->findChild<QPushButton*>("jkpsAutomaticLayout");
      if(reset){QTest::mouseClick(reset,Qt::LeftButton);operated=true;}
      dialog->reject();
    });
    check(!obs_property_button_clicked(button,source) && operated,"cancel editor");
    d=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(d,"positions"))=="0:1:2,1:0","cancel preserves source settings");
    obs_data_release(d);
    QTimer::singleShot(100,[&]{
      if(auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget()))dialog->accept();
    });
    check(!obs_property_button_clicked(button,source),"no-op accept does not rewrite source");
    // Real dialog history: a span-aware mirror, a rejected collision,
    // remove/restore lane metadata, and a branch after undo.
    operated=false;
    QTimer::singleShot(100,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
      auto* undo=dialog->findChild<QPushButton*>("jkpsLayoutUndo");
      auto* redo=dialog->findChild<QPushButton*>("jkpsLayoutRedo");
      auto* mirror=dialog->findChild<QPushButton*>("jkpsMirrorHorizontal");
      auto* vertical=dialog->findChild<QPushButton*>("jkpsMirrorVertical");
      auto* selector=dialog->findChild<QComboBox*>("jkpsSelectedInput");
      auto* remove=dialog->findChild<QPushButton*>("jkpsRemoveInput");
      auto* span=dialog->findChild<QSpinBox*>("jkpsKeySpan");
      auto* label=dialog->findChild<QLineEdit*>("jkpsKeyLabel");
      auto* artwork=dialog->findChild<QPushButton*>("jkpsKeyArtwork");
      if(!undo||!redo||!mirror||!vertical||!selector||!remove||!span||!label||!artwork){std::cerr<<"history step 14 failed: "<<(label?label->text().toStdString():"missing")<<"\n";dialog->reject();return;}
      if(undo->isEnabled()||redo->isEnabled()){std::cerr<<"history step 15 failed: "<<(label?label->text().toStdString():"missing")<<"\n";dialog->reject();return;}
      QTest::mouseClick(mirror,Qt::LeftButton);
      QTest::mouseClick(vertical,Qt::LeftButton);
      QTest::mouseClick(remove,Qt::LeftButton);
      if(selector->count()!=1){std::cerr<<"history step 19 failed: "<<(label?label->text().toStdString():"missing")<<"\n";dialog->reject();return;}
      QTest::mouseClick(undo,Qt::LeftButton);
      if(selector->count()!=2||selector->currentIndex()!=0||label->text()!="K1"||span->value()!=2||!artwork->text().contains("assigned")){std::cerr<<"history step 21 failed: "<<(label?label->text().toStdString():"missing")<<"\n";dialog->reject();return;}
      QTest::mouseClick(redo,Qt::LeftButton);
      if(selector->count()!=1){std::cerr<<"history step 23 failed: "<<(label?label->text().toStdString():"missing")<<"\n";dialog->reject();return;}
      QTest::mouseClick(undo,Qt::LeftButton);
      QTest::mouseClick(undo,Qt::LeftButton);
      // A new edit after undo invalidates redo.
      QTest::mouseClick(label,Qt::LeftButton);label->selectAll();label->insert("Mir");label->insert("rored");
      if(redo->isEnabled()){std::cerr<<"history step 28 failed: "<<(label?label->text().toStdString():"missing")<<"\n";dialog->reject();return;}
      QTest::mouseClick(undo,Qt::LeftButton);
      if(label->text()!="K1"){std::cerr<<"history step 30 failed: "<<(label?label->text().toStdString():"missing")<<"\n";dialog->reject();return;}
      QTest::mouseClick(undo,Qt::LeftButton);
      if(undo->isEnabled()){std::cerr<<"history step 32 failed: "<<(label?label->text().toStdString():"missing")<<"\n";dialog->reject();return;}
      auto* accent=dialog->findChild<QPushButton*>("jkpsKeyAccent");
      auto* inherit=dialog->findChild<QPushButton*>("jkpsInheritAccent");
      auto* threshold=dialog->findChild<QSpinBox*>("jkpsControllerThreshold");
      auto* canvas=dialog->findChild<QWidget*>("jkpsLayoutCanvas");
      if(!accent||!inherit||!threshold||!canvas){dialog->reject();return;}
      auto initial_color=accent->icon().pixmap(16,16).toImage();
      QTest::mouseClick(inherit,Qt::LeftButton);
      if(accent->icon().pixmap(16,16).toImage()==initial_color){dialog->reject();return;}
      QTest::mouseClick(undo,Qt::LeftButton);
      if(accent->icon().pixmap(16,16).toImage()!=initial_color){dialog->reject();return;}
      int old_threshold=threshold->value();threshold->setValue(old_threshold+1);
      QTest::mouseClick(undo,Qt::LeftButton);
      if(threshold->value()!=old_threshold){dialog->reject();return;}
      QTest::mouseClick(redo,Qt::LeftButton);
      if(threshold->value()!=old_threshold+1){dialog->reject();return;}
      QTest::mouseClick(undo,Qt::LeftButton);
      operated=true;dialog->accept();
    });
    check(!obs_property_button_clicked(button,source)&&operated,"complete history undo is a no-op apply");
    operated=false;
    QTimer::singleShot(100,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
      auto* undo=dialog->findChild<QPushButton*>("jkpsLayoutUndo");
      auto* redo=dialog->findChild<QPushButton*>("jkpsLayoutRedo");
      auto* threshold=dialog->findChild<QSpinBox*>("jkpsControllerThreshold");
      if(!undo||!redo||!threshold){dialog->reject();return;}
      for(int i=0;i<45;++i)threshold->setValue(20+i);
      int steps=0;while(undo->isEnabled()&&steps<50){undo->click();++steps;}
      if(steps!=40||threshold->value()!=24){std::cerr<<"history bound: "<<steps<<" / "<<threshold->value()<<"\n";dialog->reject();return;}
      steps=0;while(redo->isEnabled()&&steps<50){redo->click();++steps;}
      operated=steps==40&&threshold->value()==64;dialog->reject();
    });
    check(!obs_property_button_clicked(button,source)&&operated,"bounded history and cancel");
    d=obs_source_get_settings(source);
    check(obs_data_get_int(d,"pad_threshold")==60&&std::string(obs_data_get_string(d,"key_colors"))=="#aabbccdd,","cancel and history preserve source values");
    obs_data_release(d);
    // Persist a reflected layout, then undo it in a separate editor using
    // a second reflection (the geometry is an involution).
    for(int iteration=0;iteration<2;++iteration){
      operated=false;
      QTimer::singleShot(100,[&]{
        auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
        auto* mirror=dialog->findChild<QPushButton*>("jkpsMirrorVertical");
        if(mirror){QTest::mouseClick(mirror,Qt::LeftButton);operated=true;dialog->accept();}
        else dialog->reject();
      });
      check(obs_property_button_clicked(button,source)&&operated,"mirror apply");
      d=obs_source_get_settings(source);
      check(std::string(obs_data_get_string(d,"positions"))==(iteration==0?"0:0:2,1:1":"0:1:2,1:0"),"mirror applied with spans");
      check(std::string(obs_data_get_string(d,"keys"))=="z:K1,x:X"&&std::string(obs_data_get_string(d,"key_colors"))=="#aabbccdd,","mirror leaves bindings and colors intact");
      auto* array=obs_data_get_array(d,"svg_art");check(obs_data_array_count(array)==1,"mirror retains SVG");
      auto* item=obs_data_array_item(array,0);check(std::string(obs_data_get_string(item,"input"))=="z","mirror preserves SVG association");
      obs_data_release(item);obs_data_array_release(array);obs_data_release(d);
    }
    const auto skin=temp.filePath("export.jkps-skin");
    auto* export_button=obs_properties_get(props,"export_skin");
    auto* import_button=obs_properties_get(props,"import_skin");
    check(export_button && import_button && !obs_properties_get(props,"skin_import_path") && !obs_properties_get(props,"skin_export_path"),"one-step native skin actions");
    auto select_skin=[&]{
      QTimer::singleShot(100,[&]{
        auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if(!dialog){if(auto* modal=qobject_cast<QDialog*>(QApplication::activeModalWidget()))modal->reject();return;}
        dialog->setDirectory(QFileInfo(skin).absolutePath());
        dialog->selectFile(QFileInfo(skin).fileName());
        if(auto* edit=dialog->findChild<QLineEdit*>("fileNameEdit"))edit->setText(QFileInfo(skin).fileName());
        QMetaObject::invokeMethod(dialog,"accept",Qt::QueuedConnection);
      });
    };
    select_skin();
    obs_property_button_clicked(export_button,source);
    check(QFileInfo(skin).size()>0,"actual properties export writes skin");
    auto* library=obs_properties_get(props,"skin_library");check(library,"local skin library action");
    auto before_library=baseline();
    operated=false;
    QTimer::singleShot(100,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if(!dialog||dialog->objectName()!="jkpsSkinLibrary"){if(dialog)dialog->reject();return;}
      auto* save=dialog->findChild<QPushButton*>("jkpsLibrarySave");
      auto* list=dialog->findChild<QListWidget*>("jkpsLibraryList");
      auto* favorite=dialog->findChild<QPushButton*>("jkpsLibraryFavorite");
      auto* preview=dialog->findChild<QLabel*>("jkpsLibraryPreview");
      auto* search=dialog->findChild<QLineEdit*>("jkpsLibrarySearch");
      auto* only=dialog->findChild<QCheckBox*>("jkpsLibraryFavoritesOnly");
      if(!save||!list||!favorite||!preview||!search||!only){dialog->reject();return;}
      QTimer::singleShot(100,[]{
        auto* name=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        if(name){name->setTextValue("Test favorite");name->accept();}
        else if(auto* modal=qobject_cast<QDialog*>(QApplication::activeModalWidget()))modal->reject();
      });
      save->click();
      if(list->count()!=1||preview->pixmap().isNull()||!favorite->isEnabled()){dialog->reject();return;}
      only->setChecked(true);
      if(list->count()!=0){dialog->reject();return;}
      only->setChecked(false);favorite->click();only->setChecked(true);
      if(list->count()!=1||!list->currentItem()->data(Qt::UserRole+1).toBool()){dialog->reject();return;}
      search->setText("not present");
      if(list->count()!=0){dialog->reject();return;}
      search->clear();
      auto* add=dialog->findChild<QPushButton*>("jkpsLibraryAdd");
      if(!add){dialog->reject();return;}
      QTimer::singleShot(100,[&]{
        auto* file=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if(!file){if(auto* modal=qobject_cast<QDialog*>(QApplication::activeModalWidget()))modal->reject();return;}
        file->setDirectory(QFileInfo(skin).absolutePath());
        file->selectFile(QFileInfo(skin).fileName());
        if(auto* edit=file->findChild<QLineEdit*>("fileNameEdit"))edit->setText(QFileInfo(skin).fileName());
        QTimer::singleShot(100,[]{
          auto* name=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
          if(name){name->setTextValue("Imported copy");name->accept();}
          else if(auto* modal=qobject_cast<QDialog*>(QApplication::activeModalWidget()))modal->reject();
        });
        QMetaObject::invokeMethod(file,"accept",Qt::QueuedConnection);
      });
      add->click();
      if(list->count()!=2||list->currentItem()->data(Qt::UserRole).toString()!="Imported copy"){dialog->reject();return;}
      only->setChecked(true);
      operated=list->count()==1&&!preview->pixmap().isNull();
      if(qEnvironmentVariableIsSet("JKPS_LIBRARY_SCREENSHOT"))dialog->grab().save(qEnvironmentVariable("JKPS_LIBRARY_SCREENSHOT"));
      dialog->reject();
    });
    check(!obs_property_button_clicked(library,source)&&operated&&baseline()==before_library,"library save favorite search preview and cancel source");
    check(QFileInfo(temp.filePath("jkps/skins/Test favorite.jkps-skin")).isFile()&&
          QFileInfo(temp.filePath("jkps/skins/Test favorite.jkps-skin.favorite")).isFile(),"library persistent pack and favorite");

    d=obs_data_create();obs_data_set_string(d,"positions","");obs_data_set_string(d,"keys","a:A");
    obs_source_update(source,d);obs_data_release(d);QTest::qWait(100);
    auto choose_parts=[&](int mode){
      QTimer::singleShot(230,[&,mode]{
        auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog||dialog->objectName()!="jkpsSkinParts"){if(dialog)dialog->reject();return;}
        auto* layout=dialog->findChild<QCheckBox*>("jkpsSkinLayout");
        auto* panels=dialog->findChild<QCheckBox*>("jkpsSkinPanels");
        auto* appearance=dialog->findChild<QCheckBox*>("jkpsSkinAppearance");
        auto* effects=dialog->findChild<QCheckBox*>("jkpsSkinEffects");
        auto* artwork=dialog->findChild<QCheckBox*>("jkpsSkinArtwork");
        if(!layout||!panels||!appearance||!effects||!artwork||
           layout->isChecked()||panels->isChecked()||!appearance->isChecked()||!effects->isChecked()||!artwork->isChecked()){
          dialog->reject();return;
        }
        if(mode==2){dialog->reject();operated=true;return;}
        if(mode==1){layout->setChecked(true);panels->setChecked(true);}
        operated=true;dialog->accept();
      });
    };
    operated=false;
    QTimer::singleShot(100,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if(!dialog||dialog->objectName()!="jkpsSkinLibrary"){if(dialog)dialog->reject();return;}
      auto* list=dialog->findChild<QListWidget*>("jkpsLibraryList");
      auto* buttons=dialog->findChild<QDialogButtonBox*>();
      if(!list||list->count()!=2||!list->currentItem()->data(Qt::UserRole+1).toBool()||!buttons){dialog->reject();return;}
      choose_parts(0);buttons->button(QDialogButtonBox::Ok)->click();
    });
    check(obs_property_button_clicked(library,source)&&operated,"library reopens favorite and selectively applies");
    d=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(d,"keys"))=="a:A","library default import preserves bindings");
    obs_data_release(d);
    operated=false;select_skin();choose_parts(2);
    check(!obs_property_button_clicked(import_button,source)&&operated,"component selection cancellation");
    d=obs_source_get_settings(source);check(std::string(obs_data_get_string(d,"keys"))=="a:A","cancel preserves bindings");obs_data_release(d);
    operated=false;select_skin();choose_parts(0);
    check(obs_property_button_clicked(import_button,source)&&operated,"default selective import");
    d=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(d,"keys"))=="a:A"&&std::string(obs_data_get_string(d,"positions")).empty(),"default import preserves layout");
    obs_data_release(d);
    operated=false;select_skin();choose_parts(1);
    check(obs_property_button_clicked(import_button,source)&&operated,"explicit full skin import refreshes source");
    QTimer::singleShot(100,[]{if(auto* dialog=qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))dialog->reject();});
    check(!obs_property_button_clicked(import_button,source),"cancel file picker leaves source unchanged");
    d=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(d,"keys"))=="z:K1,x:X" &&
          std::string(obs_data_get_string(d,"positions"))=="0:1:2,1:0","skin restores layout and labels");
    art_array=obs_data_get_array(d,"svg_art");art=obs_data_array_item(art_array,0);
    check(QFileInfo(QString::fromUtf8(obs_data_get_string(art,"idle"))).isFile() &&
          QString::fromUtf8(obs_data_get_string(art,"idle")).startsWith(temp.path()),"skin extracts assets into isolated module config");
    obs_data_release(art);obs_data_array_release(art_array);obs_data_release(d);
    // Missing persistent identity stays selected in the editor and the
    // source property list. Switching back to numbered mode is undoable.
    const char* missing_controller="/dev/input/by-id/jkps-fixture-nonexistent";
    d=obs_data_create();obs_data_set_string(d,"pad_path",missing_controller);
    obs_data_set_int(d,"pad_index",15);obs_source_update(source,d);obs_data_release(d);
    QTest::qWait(100);
    auto* device_props=obs_source_properties(source);
    auto* analytics=obs_properties_get(device_props,"analytics_preset");
    check(analytics&&obs_property_list_item_count(analytics)==5,"analytics profiles registered");
    for(auto* key:{"analytics_window","analytics_chord","analytics_burst","analytics_cadence","analytics_stream_gap","analytics_stream_min"})
      check(obs_properties_get(device_props,key)!=nullptr,"custom analytics control registered");
    auto* analytics_defaults=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(analytics_defaults,"analytics_preset"))=="standard"&&
      obs_data_get_int(analytics_defaults,"analytics_window")==12&&obs_data_get_int(analytics_defaults,"analytics_burst")==250,
      "analytics controls preserve default settings");
    obs_data_release(analytics_defaults);
    auto* identity_prop=obs_properties_get(device_props,"pad_path");
    bool preserved=false;
    for(size_t i=0;identity_prop&&i<obs_property_list_item_count(identity_prop);++i)
      preserved|=std::string(obs_property_list_item_string(identity_prop,i))==missing_controller;
    obs_properties_destroy(device_props);check(preserved,"unavailable persistent controller listed");
    operated=false;
    QTimer::singleShot(100,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if(!dialog)return;
      auto* device=dialog->findChild<QComboBox*>("jkpsControllerDevice");
      auto* undo=dialog->findChild<QPushButton*>("jkpsLayoutUndo");
      if(!device||!undo||device->currentData().toString()!=missing_controller){dialog->reject();return;}
      device->setCurrentIndex(device->findData(15));
      if(device->currentData().toInt()!=15||!undo->isEnabled()){dialog->reject();return;}
      undo->click();
      operated=device->currentData().toString()==missing_controller;
      dialog->accept();
    });
    check(!obs_property_button_clicked(button,source)&&operated,"controller identity undo and no-op apply");
    d=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(d,"pad_path"))==missing_controller,"stable path retained after editor");
    obs_data_release(d);
    // Use an unused fixture joystick index rather than polling a physical controller.
    d=obs_data_create();obs_data_set_string(d,"pad_path","");obs_data_set_int(d,"pad_index",15);obs_source_update(source,d);obs_data_release(d);
    // Rebind a key without knowing X11 keysym names; its artwork and slot follow it.
    operated=false;
    QTimer::singleShot(80,[&]{
      auto* editor=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if(!editor)return;
      auto* rebind=editor->findChild<QPushButton*>("jkpsRebindInput");
      if(!rebind){editor->reject();return;}
      QTimer::singleShot(60,[&]{
        auto* capture=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!capture||capture->objectName()!="jkpsInputCapture"){if(capture)capture->reject();return;}
        QTest::keyClick(capture,Qt::Key_C);
      });
      QTest::mouseClick(rebind,Qt::LeftButton);
      auto* add=editor->findChild<QPushButton*>("jkpsAddInput");
      if(!add){editor->reject();return;}
      QTimer::singleShot(60,[&]{
        auto* capture=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!capture||capture->objectName()!="jkpsInputCapture"){if(capture)capture->reject();return;}
        QTest::keyClick(capture,Qt::Key_F);
      });
      QTest::mouseClick(add,Qt::LeftButton);
      operated=true;editor->accept();
    });
    check(obs_property_button_clicked(button,source)&&operated,"capture and add input in visual editor");
    d=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(d,"keys"))=="c:K1,x:X,f:f","capture preserves labels and adds input");
    art_array=obs_data_get_array(d,"svg_art");art=obs_data_array_item(art_array,0);
    check(std::string(obs_data_get_string(art,"input"))=="c","SVG follows rebound lane");
    obs_data_release(art);obs_data_array_release(art_array);obs_data_release(d);
    operated=false;
    QTimer::singleShot(80,[&]{
      auto* editor=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!editor)return;
      auto* selector=editor->findChild<QComboBox*>("jkpsSelectedInput");
      auto* rebind=editor->findChild<QPushButton*>("jkpsRebindInput");
      auto* remove=editor->findChild<QPushButton*>("jkpsRemoveInput");
      if(!selector||!rebind||!remove){editor->reject();return;}
      QTimer::singleShot(60,[&]{
        if(auto* capture=qobject_cast<QDialog*>(QApplication::activeModalWidget()))QTest::keyClick(capture,Qt::Key_X);
      });
      QTest::mouseClick(rebind,Qt::LeftButton);
      if(selector->itemText(0)!="c"){editor->reject();return;}
      QTimer::singleShot(60,[&]{
        if(auto* capture=qobject_cast<QDialog*>(QApplication::activeModalWidget()))QTest::mouseClick(capture,Qt::RightButton,Qt::NoModifier,QPoint(8,8));
      });
      QTest::mouseClick(rebind,Qt::LeftButton);
      if(selector->itemText(0)!="Mouse2"){editor->reject();return;}
      selector->setCurrentIndex(2);QTest::mouseClick(remove,Qt::LeftButton);
      operated=true;editor->accept();
    });
    check(obs_property_button_clicked(button,source)&&operated,"duplicate rejection, mouse binding and removal");
    d=obs_source_get_settings(source);
    check(std::string(obs_data_get_string(d,"keys"))=="Mouse2:K1,x:X","duplicate not applied, removal persisted");
    obs_data_release(d);
    auto* font=obs_properties_get(props,"choose_font");
    check(font!=nullptr,"native font chooser");
    QTimer::singleShot(100,[&]{
      if(auto* dialog=qobject_cast<QFontDialog*>(QApplication::activeModalWidget()))dialog->reject();
    });
    check(!obs_property_button_clicked(font,source),"font picker cancel");
    auto* cat_settings=obs_data_create();
    obs_data_set_string(cat_settings,"character_preset","seeded");
    obs_data_set_string(cat_settings,"character_seed","fixture");
    auto* cat=obs_source_create("jkps.companion","Seed editor fixture",cat_settings,nullptr);
    obs_data_release(cat_settings);check(cat!=nullptr,"companion source");
    auto* cat_props=obs_source_properties(cat);
    auto* visual=obs_properties_get(cat_props,"visual_layout");
    check(visual,"independent layout action");
    auto finger_dialog=[&](obs_property_t* action,bool linked,bool apply,bool remove_lane){
      operated=false;
      QTimer::singleShot(100,[&,linked,apply,remove_lane]{
        auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog||dialog->objectName()!="jkpsLayoutEditor"){if(dialog)dialog->reject();return;}
        auto* picker=dialog->findChild<QComboBox*>("jkpsFingerAssignment");
        auto* selector=dialog->findChild<QComboBox*>("jkpsSelectedInput");
        auto* undo=dialog->findChild<QPushButton*>("jkpsLayoutUndo");
        auto* redo=dialog->findChild<QPushButton*>("jkpsLayoutRedo");
        auto* remove=dialog->findChild<QPushButton*>("jkpsRemoveInput");
        auto* span=dialog->findChild<QSpinBox*>("jkpsKeySpan");
        if(!picker||!selector||!undo||!redo||!remove||!span||
           picker->count()!=9||selector->count()<2||remove->isEnabled()==linked||span->isEnabled()==linked){dialog->reject();return;}
        selector->setCurrentIndex(0);picker->setCurrentIndex(picker->findData(0));
        selector->setCurrentIndex(1);picker->setCurrentIndex(picker->findData(5));
        undo->click();if(picker->currentData().toInt()!=-1){dialog->reject();return;}
        redo->click();if(picker->currentData().toInt()!=5){dialog->reject();return;}
        if(remove_lane){
          selector->setCurrentIndex(0);remove->click();
          if(picker->currentData().toInt()!=5){dialog->reject();return;}
          undo->click();if(picker->currentData().toInt()!=0){dialog->reject();return;}
          redo->click();if(picker->currentData().toInt()!=5){dialog->reject();return;}
        }
        operated=true;if(apply)dialog->accept();else dialog->reject();
      });
      return obs_property_button_clicked(action,cat);
    };
    check(!finger_dialog(visual,false,false,false)&&operated,"finger mapping cancel and undo/redo");
    cat_settings=obs_source_get_settings(cat);
    check(std::string(obs_data_get_string(cat_settings,"companion_finger_map")).empty(),"cancel preserves finger map");
    obs_data_release(cat_settings);
    check(finger_dialog(visual,false,true,true)&&operated,"independent mapping and lane removal");
    cat_settings=obs_source_get_settings(cat);
    check(std::string(obs_data_get_string(cat_settings,"companion_finger_map"))=="R2","removed lane preserves surviving assignment");
    obs_data_release(cat_settings);
    auto* link_patch=obs_data_create();obs_data_set_string(link_patch,"companion_link",obs_source_get_uuid(source));
    obs_data_set_string(link_patch,"companion_finger_map","");
    obs_source_update(cat,link_patch);obs_data_release(link_patch);
    auto parent_before=baseline();
    auto* linked_fingers=obs_properties_get(cat_props,"visual_fingers");
    check(linked_fingers&&finger_dialog(linked_fingers,true,true,false)&&operated,"linked finger-only layout edit");
    cat_settings=obs_source_get_settings(cat);
    check(std::string(obs_data_get_string(cat_settings,"companion_finger_map"))=="L1,R2"&&baseline()==parent_before,"linked edit only changes Companion");
    obs_data_release(cat_settings);
    // The parent may be edited externally while the modal is open.
    // Reject a stale assignment rather than applying it to a new lane order.
    operated=false;
    QTimer::singleShot(100,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if(!dialog){return;}
      auto* picker=dialog->findChild<QComboBox*>("jkpsFingerAssignment");
      if(!picker){dialog->reject();return;}
      picker->setCurrentIndex(picker->findData(2));
      auto* patch=obs_data_create();obs_data_set_string(patch,"keys","x:X,Mouse2:K1");
      obs_source_update(source,patch);obs_data_release(patch);
      operated=true;dialog->accept();
    });
    check(!obs_property_button_clicked(linked_fingers,cat)&&operated,"stale parent layout edit rejected");
    cat_settings=obs_source_get_settings(cat);
    check(std::string(obs_data_get_string(cat_settings,"companion_finger_map"))=="L1,R2","stale edit leaves Companion unchanged");
    obs_data_release(cat_settings);
    auto* parent_restore=obs_data_create_from_json(parent_before.c_str());
    obs_source_update(source,parent_restore);obs_data_release(parent_restore);
    link_patch=obs_data_create();obs_data_set_string(link_patch,"companion_link","");
    obs_source_update(cat,link_patch);obs_data_release(link_patch);
    auto* geometry=obs_properties_get(cat_props,"companion_appearance");
    auto* finish=obs_properties_get(cat_props,"companion_finish");
    check(geometry&&finish&&obs_property_list_item_count(geometry)==4&&obs_property_list_item_count(finish)==3,"native controller presentation choices");
    auto* appearance_defaults=obs_source_get_settings(cat);
    check(std::string(obs_data_get_string(appearance_defaults,"companion_appearance"))=="auto"&&std::string(obs_data_get_string(appearance_defaults,"companion_finish"))=="classic","existing appearance defaults preserved");
    obs_data_release(appearance_defaults);
    auto* relative=obs_properties_get(cat_props,"companion_relative");
    auto* relative_defaults=obs_source_get_settings(cat);
    check(relative&&!obs_data_get_bool(relative_defaults,"companion_relative")&&obs_data_get_int(relative_defaults,"encoder_left")==-1&&obs_data_get_int(relative_defaults,"encoder_right")==-1,"relative encoder default is disabled");
    obs_data_release(relative_defaults);
    check(obs_properties_get(cat_props,"encoder_path")&&obs_properties_get(cat_props,"encoder_left")&&obs_properties_get(cat_props,"encoder_right")&&obs_properties_get(cat_props,"encoder_counts_left"),"relative device and calibration controls");
    auto* analog=obs_properties_get(cat_props,"companion_analog");
    auto* axis_defaults=obs_source_get_settings(cat);
    check(analog&&!obs_data_get_bool(axis_defaults,"companion_analog"),"measured controller axis opt-in preserves existing default");
    obs_data_release(axis_defaults);
    auto* individual=obs_properties_get(cat_props,"companion_fingers");
    auto* assignments=obs_properties_get(cat_props,"companion_finger_map");
    check(individual&&assignments&&obs_properties_get(cat_props,"companion_expression"),"native finger and expression controls");
    auto* animation_settings=obs_data_create();
    obs_data_set_bool(animation_settings,"companion_fingers",false);obs_property_modified(individual,animation_settings);
    check(!obs_property_visible(assignments),"finger map hidden when disabled");
    obs_data_set_bool(animation_settings,"companion_fingers",true);obs_property_modified(individual,animation_settings);
    check(obs_property_visible(assignments),"finger map shown when enabled");obs_data_release(animation_settings);
    auto* reactions=obs_properties_get(cat_props,"companion_reactions");
    auto* provider=obs_properties_get(cat_props,"telemetry_provider");
    auto* reaction_guide=obs_properties_get(cat_props,"reaction_link_guide");
    check(reactions&&provider&&reaction_guide,"native game reaction controls");
    bool appbridge=false;for(size_t i=0;i<obs_property_list_item_count(provider);++i)
      appbridge|=std::string(obs_property_list_item_string(provider,i))=="appbridge";
    check(appbridge,"AppBridge selectable in real Companion properties");
    const char* reaction_options[]={"reaction_combo_step","reaction_duration","reaction_milestone","reaction_miss","reaction_slider","reaction_rest","reaction_results"};
    for(auto* key:reaction_options)check(obs_properties_get(cat_props,key)!=nullptr,"native reaction policy control registered");
    auto* reaction_defaults=obs_source_get_settings(cat);
    check(obs_data_get_int(reaction_defaults,"reaction_combo_step")==100&&obs_data_get_int(reaction_defaults,"reaction_duration")==100&&obs_data_get_bool(reaction_defaults,"reaction_rest"),"reaction policy preserves prior defaults");
    obs_data_release(reaction_defaults);
    auto* reaction_settings=obs_data_create();
    obs_data_set_bool(reaction_settings,"companion_reactions",true);
    obs_property_modified(reactions,reaction_settings);
    check(obs_property_visible(provider)&&!obs_property_visible(reaction_guide),"independent reactions can select provider without artwork");
    obs_data_set_string(reaction_settings,"telemetry_provider","appbridge");
    obs_property_modified(provider,reaction_settings);
    check(!obs_property_visible(obs_properties_get(cat_props,"tosu_port"))&&!obs_property_visible(obs_properties_get(cat_props,"sc_port")),"native Unix socket has no port control");
    for(auto* key:reaction_options)check(obs_property_visible(obs_properties_get(cat_props,key)),"reaction policy visible when enabled");
    obs_data_set_bool(reaction_settings,"companion_reactions",false);obs_property_modified(reactions,reaction_settings);
    for(auto* key:reaction_options)check(!obs_property_visible(obs_properties_get(cat_props,key)),"reaction policy hidden when disabled");
    obs_data_set_bool(reaction_settings,"companion_reactions",true);obs_property_modified(reactions,reaction_settings);
    obs_data_set_string(reaction_settings,"companion_link",obs_source_get_uuid(source));
    obs_property_modified(obs_properties_get(cat_props,"companion_link"),reaction_settings);
    check(!obs_property_visible(provider)&&obs_property_visible(reaction_guide),"linked reactions use parent provider");
    obs_data_release(reaction_settings);
    auto* aim=obs_properties_get(cat_props,"companion_aim_hand");
    auto* device=obs_properties_get(cat_props,"tablet_path");
    auto* rotation=obs_properties_get(cat_props,"aim_rotation");
    check(aim&&device&&rotation&&obs_property_list_item_count(aim)==3&&obs_property_list_item_count(rotation)==4,"native aiming controls");
    cat_settings=obs_source_get_settings(cat);
    check(std::string(obs_data_get_string(cat_settings,"companion_aim_hand"))=="off","aiming remains opt-in");
    obs_data_release(cat_settings);cat_settings=obs_data_create();
    obs_data_set_string(cat_settings,"companion_aim_hand","right");
    obs_property_modified(aim,cat_settings);
    check(obs_property_visible(device)&&obs_property_visible(rotation),"independent aiming controls visible");
    obs_data_set_string(cat_settings,"companion_link",obs_source_get_uuid(source));
    obs_property_modified(obs_properties_get(cat_props,"companion_link"),cat_settings);
    check(!obs_property_visible(device)&&obs_property_visible(rotation)&&obs_property_visible(obs_properties_get(cat_props,"aim_link_guide")),"linked aiming uses parent device");
    auto* aim_device=obs_properties_get(cat_props,"companion_aim_device");
    check(aim_device&&obs_property_list_item_count(aim_device)==2,"pointer source picker");
    obs_data_set_string(cat_settings,"companion_aim_device","mouse");
    obs_property_modified(aim_device,cat_settings);
    check(!obs_property_visible(device)&&obs_property_visible(obs_properties_get(cat_props,"mouse_link_guide"))&&
          !obs_property_visible(obs_properties_get(cat_props,"aim_link_guide")),"linked mouse guide");
    obs_data_set_string(cat_settings,"companion_link","");
    obs_property_modified(obs_properties_get(cat_props,"companion_link"),cat_settings);
    check(!obs_property_visible(device)&&!obs_property_visible(obs_properties_get(cat_props,"mouse_link_guide"))&&
          obs_property_visible(obs_properties_get(cat_props,"mouse_aim_guide")),"independent mouse guide");
    obs_data_release(cat_settings);
    check(obs_property_button_clicked(obs_properties_get(cat_props,"shuffle_seed"),cat),"shuffle seed");
    cat_settings=obs_source_get_settings(cat);
    const std::string shuffled=obs_data_get_string(cat_settings,"character_seed");
    check(shuffled!="fixture"&&!shuffled.empty(),"shuffle creates reproducible new seed");
    obs_data_release(cat_settings);
    obs_property_button_clicked(obs_properties_get(cat_props,"copy_seed"),cat);
    check(QApplication::clipboard()->text().toStdString()==shuffled,"copy selected seed");
    check(obs_property_button_clicked(obs_properties_get(cat_props,"previous_seed"),cat),"restore previous seed");
    cat_settings=obs_source_get_settings(cat);
    check(std::string(obs_data_get_string(cat_settings,"character_seed"))=="fixture","previous seed restored");
    obs_data_release(cat_settings);
    auto* workshop=obs_properties_get(cat_props,"character_workshop");
    check(workshop!=nullptr,"native character workshop button");
    auto open_workshop=[&](bool apply){
      QTimer::singleShot(100,[&,apply]{
        auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog||dialog->objectName()!="jkpsCharacterWorkshop"){if(dialog)dialog->reject();return;}
        auto* species=dialog->findChild<QComboBox*>("jkpsWorkshopSpecies");
        auto* name=dialog->findChild<QLineEdit*>("jkpsRecipeName");
        auto* preview=dialog->findChild<QWidget*>("jkpsWorkshopPreview");
        auto* pose=dialog->findChild<QComboBox*>("jkpsWorkshopPose");
        if(!species||!name||!preview||!pose||pose->count()!=21){dialog->reject();return;}
        auto mode_image=[&](int index){
          pose->setCurrentIndex(index);return preview->grab().toImage();
        };
        const auto plain=mode_image(0);
        for(int i=6;i<21;++i)if(mode_image(i)==plain){dialog->reject();return;}
        auto* geometry=dialog->findChild<QComboBox*>("jkpsWorkshopControllerGeometry");
        auto* finish=dialog->findChild<QComboBox*>("jkpsWorkshopControllerFinish");
        if(!geometry||!finish){dialog->reject();return;}
        auto basic=mode_image(17);geometry->setCurrentIndex(2);
        if(preview->grab().toImage()==basic){dialog->reject();return;}
        auto expanded=preview->grab().toImage();finish->setCurrentIndex(1);
        if(preview->grab().toImage()==expanded){dialog->reject();return;}
        geometry->setCurrentIndex(0);finish->setCurrentIndex(0);
        auto drum_pads=mode_image(14);geometry->setCurrentIndex(3);
        if(preview->grab().toImage()==drum_pads){dialog->reject();return;}
        auto roll=mode_image(19);if(mode_image(20)==roll){dialog->reject();return;}
        geometry->setCurrentIndex(0);

        pose->setCurrentIndex(7);
        QTest::mouseMove(preview,QPoint(preview->width()/3,preview->height()/2));
        const auto aim1=preview->grab().toImage();
        QTest::mouseMove(preview,QPoint(preview->width()*2/3,preview->height()/2));
        if(preview->grab().toImage()==aim1){dialog->reject();return;}

        species->setCurrentIndex(6);
        name->setText("Fixture Robot");QMetaObject::invokeMethod(name,"editingFinished");
        QTest::qWait(100);
        if(auto* path=std::getenv("JKPS_WORKSHOP_PREVIEW"))dialog->grab().save(QString::fromUtf8(path));
        operated=true;
        if(apply)dialog->accept();else dialog->reject();
      });
      return obs_property_button_clicked(workshop,cat);
    };
    operated=false;check(!open_workshop(false)&&operated,"workshop cancel leaves source unchanged");
    cat_settings=obs_source_get_settings(cat);
    check(std::string(obs_data_get_string(cat_settings,"character_preset"))=="seeded","cancel preserves preset");obs_data_release(cat_settings);
    operated=false;check(open_workshop(true)&&operated,"apply native workshop draft");
    cat_settings=obs_source_get_settings(cat);
    check(std::string(obs_data_get_string(cat_settings,"character_preset"))=="workshop"&&
          std::string(obs_data_get_string(cat_settings,"character_recipe")).find("Fixture Robot")!=std::string::npos,"workshop persists resolved recipe");
    check(std::string(obs_data_get_string(cat_settings,"character_seed"))=="fixture","recipe preserves seed settings");
    obs_data_release(cat_settings);
    const auto recipe_path=temp.path()+"/fixture.jkps-character";
    const auto photo_path=temp.path()+"/pet.png";
    QImage photo(40,40,QImage::Format_ARGB32);photo.fill(qRgb(90,180,60));
    check(photo.save(photo_path),"photo fixture");
    auto choose_file=[&](const QString& path,bool confirm=false){
      QTimer::singleShot(80,[&,path,confirm]{
        auto* picker=qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        if(!picker){if(auto* modal=qobject_cast<QDialog*>(QApplication::activeModalWidget()))modal->reject();return;}
        picker->setDirectory(QFileInfo(path).absolutePath());picker->selectFile(QFileInfo(path).fileName());
        if(auto* edit=picker->findChild<QLineEdit*>("fileNameEdit"))edit->setText(QFileInfo(path).fileName());
        if(confirm)QTimer::singleShot(100,[&]{
          if(auto* msg=qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))msg->button(QMessageBox::Yes)->click();
        });
        QMetaObject::invokeMethod(picker,"accept",Qt::QueuedConnection);
      });
    };
    operated=false;
    QTimer::singleShot(100,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());if(!dialog)return;
      auto button=[&](const QString& title)->QPushButton*{
        for(auto* b:dialog->findChildren<QPushButton*>())if(b->text()==title)return b;
        return nullptr;
      };
      auto* species=dialog->findChild<QComboBox*>("jkpsWorkshopSpecies");
      auto* save=button("Export recipe…");auto* load=button("Open recipe…");
      auto* photo=button("Photo colors…");auto* store=button("Save to library");
      auto* undo=button("Undo");auto* redo=button("Redo");
      if(!species||!save||!load||!photo||!store||!undo||!redo){dialog->reject();return;}
      species->setCurrentIndex(2);undo->click();
      if(species->currentIndex()!=6){dialog->reject();return;}
      redo->click();if(species->currentIndex()!=2){dialog->reject();return;}
      choose_file(recipe_path);save->click();
      if(!QFileInfo(recipe_path).isFile()){dialog->reject();return;}
      store->click();
      const auto folder=QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)+"/jkps/characters";
      if(QDir(folder).entryList({"*.jkps-character"},QDir::Files).size()!=1){dialog->reject();return;}
      species->setCurrentIndex(1);choose_file(recipe_path);load->click();
      if(species->currentIndex()!=2){dialog->reject();return;}
      choose_file(photo_path);photo->click();
      operated=true;dialog->accept();
    });
    check(obs_property_button_clicked(workshop,cat)&&operated,"workshop undo/redo, portable recipe, library and photo import");
    cat_settings=obs_source_get_settings(cat);
    auto saved_recipe=QJsonDocument::fromJson(obs_data_get_string(cat_settings,"character_recipe")).object();
    check(saved_recipe.value("species").toInt()==2&&saved_recipe.value("coat").toString()=="#5ab43c","photo changes palette without replacing selected rig");
    obs_data_release(cat_settings);obs_properties_destroy(cat_props);obs_source_release(cat);
    const auto keyboard_path=temp.path()+"/fixture.kurokb";
    {QFile f(keyboard_path);check(f.open(QIODevice::WriteOnly),"keyboard fixture");f.write(R"({"formatVersion":1,"colors":{"key":"#112233aa","accent":"#44aaff","darkText":false}})");}
    auto* keyboard_import=obs_properties_get(props,"kurokb_colors");check(keyboard_import!=nullptr,"keyboard palette import button");
    d=obs_source_get_settings(source);std::string previous_keys=obs_data_get_string(d,"keys"),previous_colors=obs_data_get_string(d,"key_colors");obs_data_release(d);
    choose_file(keyboard_path,true);
    check(obs_property_button_clicked(keyboard_import,source),"native keyboard palette import");
    d=obs_source_get_settings(source);
    check(obs_data_get_int(d,"idle")==0xaa332211&&obs_data_get_int(d,"active")==0xffffaa44&&
          std::string(obs_data_get_string(d,"keys"))==previous_keys&&std::string(obs_data_get_string(d,"key_colors"))==previous_colors,"palette import preserves bindings and accents");
    obs_data_release(d);
    // Create only in an explicitly selected scene containing a visible parent.
    auto* setup=obs_properties_get(props,"hud_setup");check(setup,"HUD setup property");
    auto* scene=obs_scene_create("HUD setup scene");
    auto* other=obs_scene_create("Untouched scene");
    auto* hidden=obs_scene_create("Hidden parent scene");
    auto* parent_item=obs_scene_add(scene,source);
    auto* hidden_item=obs_scene_add(hidden,source);obs_sceneitem_set_visible(hidden_item,false);
    check(parent_item&&hidden_item,"scene fixture");
    auto* fixture_settings=obs_data_create();
    obs_data_set_string(fixture_settings,"hud_link",obs_source_get_uuid(source));
    obs_data_set_string(fixture_settings,"hud_panel","stats");
    auto* existing=obs_source_create("jkps.linked-hud","Existing statistics",fixture_settings,nullptr);
    obs_data_release(fixture_settings);
    auto* existing_item=obs_scene_add(scene,existing);
    vec2 original_pos{311,177};obs_sceneitem_set_pos(existing_item,&original_pos);
    obs_source_release(existing);
    auto count_items=[](obs_scene_t* s){
      int count=0;obs_scene_enum_items(s,[](obs_scene_t*,obs_sceneitem_t*,void* p){++*static_cast<int*>(p);return true;},&count);return count;
    };
    auto before_setup=baseline();
    auto run_setup=[&](bool apply,bool transparent){
      operated=false;
      QTimer::singleShot(100,[&,apply,transparent]{
        auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(!dialog||dialog->objectName()!="jkpsHudSetup"){if(dialog)dialog->reject();return;}
        auto* scenes=dialog->findChild<QComboBox*>("jkpsHudSetupScene");
        auto* list=dialog->findChild<QListWidget*>("jkpsHudSetupPanels");
        auto* data_only=dialog->findChild<QCheckBox*>("jkpsHudSetupDataOnly");
        auto* buttons=dialog->findChild<QDialogButtonBox*>();
        if(!scenes||scenes->count()!=1||scenes->currentText()!="HUD setup scene"||!list||!data_only||!buttons||data_only->isChecked()){dialog->reject();return;}
        for(int i=0;i<list->count();++i){
          auto* item=list->item(i);auto panel=item->data(Qt::UserRole).toString();
          if(panel=="stats"){
            if(item->flags().testFlag(Qt::ItemIsUserCheckable)){dialog->reject();return;}
          }else if(item->flags().testFlag(Qt::ItemIsUserCheckable))
            item->setCheckState(panel=="input"||panel=="graph"?Qt::Checked:Qt::Unchecked);
        }
        data_only->setChecked(transparent);operated=true;
        if(apply)buttons->button(QDialogButtonBox::Ok)->click();else dialog->reject();
      });
      return obs_property_button_clicked(setup,source);
    };
    check(!run_setup(false,false)&&operated&&count_items(scene)==2&&baseline()==before_setup,"HUD setup cancel leaves scene unchanged");
    run_setup(true,false);
    check(operated&&count_items(scene)==4&&count_items(other)==0&&count_items(hidden)==1&&baseline()==before_setup,"add only missing HUDs to selected scene");
    vec2 after_pos{};obs_sceneitem_get_pos(existing_item,&after_pos);
    check(after_pos.x==original_pos.x&&after_pos.y==original_pos.y,"existing HUD transform retained");
    struct SetupCheck{std::string uuid;int count=0;bool valid=true;};
    SetupCheck result{obs_source_get_uuid(source)};
    obs_scene_enum_items(scene,[](obs_scene_t*,obs_sceneitem_t* item,void* arg){
      auto& r=*static_cast<SetupCheck*>(arg);auto* s=obs_sceneitem_get_source(item);
      if(std::string(obs_source_get_id(s))!="jkps.linked-hud"||std::string(obs_source_get_name(s))=="Existing statistics")return true;
      auto* d=obs_source_get_settings(s);std::string panel=obs_data_get_string(d,"hud_panel");
      vec2 pos{},scale{};obs_sceneitem_get_pos(item,&pos);obs_sceneitem_get_scale(item,&scale);
      r.valid&=(std::string(obs_data_get_string(d,"hud_link"))==r.uuid&&(panel=="input"||panel=="graph")&&
        pos.x>=0&&pos.y>=0&&scale.x>0&&scale.x<=1&&scale.x==scale.y);
      ++r.count;obs_data_release(d);return true;
    },&result);
    check(result.valid&&result.count==2,"linked HUD UUIDs and initial transforms");
    run_setup(true,true);
    check(operated&&count_items(scene)==4,"repeat setup is idempotent");
    d=obs_source_get_settings(source);
    check(obs_data_get_bool(d,"publish_only"),"explicit data-only choice applied");
    obs_data_release(d);
    // Release scene-owned source references before shutting down libobs.
    // Scene destruction is queued; shutdown must not race it.
    for(auto* sc:{scene,other,hidden}){
      std::vector<obs_sceneitem_t*> items;
      obs_scene_enum_items(sc,[](obs_scene_t*,obs_sceneitem_t* item,void* p){
        static_cast<std::vector<obs_sceneitem_t*>*>(p)->push_back(item);return true;
      },&items);
      for(auto* item:items)obs_sceneitem_remove(item);
      obs_scene_release(sc);
    }
    obs_wait_for_destroy_queue();
    obs_properties_destroy(props);obs_source_dec_showing(source);obs_source_release(source);obs_wait_for_destroy_queue();obs_shutdown();
    std::cout<<"Native Qt properties callback, drag, resize, label, collision, SVG assignment, skin import/export and cancel PASS\n";
    return 0;
  }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
