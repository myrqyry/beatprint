#include "character_workshop.hpp"
#include "companion_renderer.hpp"
#include "photo_palette.hpp"
#include <QApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <functional>
#include <vector>
namespace jkps {
namespace {
QColor unpack(uint32_t c){return QColor(int(c&255),int((c>>8)&255),int((c>>16)&255));}
uint32_t pack(QColor c){return 0xff000000u|uint32_t(c.red())|(uint32_t(c.green())<<8)|(uint32_t(c.blue())<<16);}
QImage preview(const Character& c,int mode,Time now,int width=360,int height=320,std::optional<QPointF> pointer={},bool touch=false,ControllerAppearance appearance=ControllerAppearance::automatic,ControllerFinish finish=ControllerFinish::classic){
  QImage image(width,height,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);
  auto* surface=cairo_image_surface_create_for_data(image.bits(),CAIRO_FORMAT_ARGB32,width,height,image.bytesPerLine());
  auto* ctx=cairo_create(surface);
  CompanionInput in;in.layout=make_layout(4,4,"");in.accent=c.accent;in.appearance=appearance;in.finish=finish;
  for(auto label:{"D","F","J","K"})in.lanes.push_back({label,c.accent,false,-1});
  if(mode==1||mode==2){
    auto lane=mode==1?1:2;in.lanes[lane].pressed=now;in.lanes[lane].down=true;
  }else if(mode==3){
    int lane=int(now/250)%4;
    in.lanes[lane].down=now%250<155;in.lanes[lane].pressed=now-now%250;
  }else if(mode==4){for(auto& lane:in.lanes){lane.down=true;lane.pressed=now;}}
  if(mode==5)now+=13000;
  if(mode==6){in.fingers=true;in.expression=75;in.finger_map=parse_finger_map("L1,L2,R1,R2");
    for(size_t i=0;i<in.lanes.size();++i){
      in.lanes[i].down=(i+now/350)%3!=0;in.lanes[i].pressed=in.lanes[i].down?now:-1;
    }
  }
  if(mode==7||mode==8){
    in.aim.hand=AimHand::Right;in.aim.device=mode==7?AimDevice::Mouse:AimDevice::Tablet;
    in.fingers=true;in.finger_map=parse_finger_map("L1,L2,L3,L4");
    const double t=now*.002;
    const QPointF pos=pointer.value_or(QPointF(.5+.38*std::sin(t),.5+.35*std::cos(t*1.3)));
    const bool down=pointer?touch:now%500<240;
    in.pointer={true,true,down,pos.x(),pos.y(),down?(mode==7?1.:.65):0.,now};
    in.lanes[(now/250)%2].down=true;in.lanes[(now/250)%2].pressed=now;
  }
  if(mode>=9&&mode<=13){
    constexpr std::array kinds{ReactionKind::milestone,ReactionKind::miss,ReactionKind::slider_break,ReactionKind::rest,ReactionKind::results};
    const auto phase=now%3000;
    in.reaction={kinds[size_t(mode-9)],now-phase,now-phase+2300,100};
  }
  if(mode==14||mode==15||mode==16){
    in.deck=mode==14?"drums":mode==15?"guitar":"arcade";
    in.lanes.clear();
    if(mode==15){
      in.layout=make_layout(9,5,"0:0,1:0,2:0,3:0,4:0,0:1,1:1,2:1,3:1:2");
      const char* labels[]={"GREEN","RED","YELLOW","BLUE","ORANGE","STR ↑","STR ↓","STAR","WHAMMY"};
      const uint32_t colors[]={0xff63b96a,0xff6256d2,0xff6bd7e4,0xffcb9563,0xff4b9edf,0xffc4bacc,0xffc4bacc,0xffc4bacc,0xffc4bacc};
      for(size_t i=0;i<9;++i)in.lanes.push_back({labels[i],colors[i]});
      auto fret=size_t(now/500)%5, strum=size_t(5+(now/240)%2);
      in.lanes[fret].down=true;in.lanes[fret].pressed=now-now%500;
      in.lanes[strum].down=now%240<90;in.lanes[strum].pressed=now-now%240;
    }else{
      in.layout=mode==14?make_layout(4,4,""):make_layout(4,3,"0:1,1:0,2:1,1:2");
      const char* drum_labels[]={"KAT L","DON L","DON R","KAT R"};
      const char* arcade_labels[]={"←","↑","→","↓"};
      for(size_t i=0;i<4;++i)in.lanes.push_back({mode==14?drum_labels[i]:arcade_labels[i],
        mode==14?(i==0||i==3?0xffce8532:0xff464ce3):c.accent});
      auto lane=size_t(now/220)%4;in.lanes[lane].down=now%220<100;in.lanes[lane].pressed=now-now%220;
    }
  }
  if(mode==17||mode==18){
    in.deck="arcade";in.lanes.clear();
    if(mode==17){
      in.layout=make_layout(10,4,"0:0,1:0,2:0,3:0,0:1,1:1,2:1,3:1,0:2:2,2:2:2");
      const char* names[]={"VOL L−","VOL L+","VOL R−","VOL R+","BT A","BT B","BT C","BT D","FX L","FX R"};
      for(size_t i=0;i<10;++i)in.lanes.push_back({names[i],i<2?0xffdba76c:i<4?0xffb46cd9:c.accent});
      for(size_t i:{size_t((now/900)%2),size_t(2+(now/1200)%2)}){
        in.lanes[i].down=true;in.lanes[i].pressed=now-now%(i<2?900:1200);
      }
    }else{
      in.layout=make_layout(9,8,"0:0,0:1,1:1,2:0,3:1,4:0,5:1,6:0,7:1");
      const char* names[]={"SCR−","SCR+","1","2","3","4","5","6","7"};
      for(auto* label:names)in.lanes.push_back({label,c.accent});
      auto lane=size_t((now/600)%2);in.lanes[lane].down=true;in.lanes[lane].pressed=now-now%600;
      auto key=size_t(2+(now/180)%7);in.lanes[key].down=true;in.lanes[key].pressed=now-now%180;
    }
  }
  if(mode==19||mode==20){
    in.deck="drums";in.lanes.clear();in.layout=make_layout(4,4,"");
    const char* names[]={"KAT L","DON L","DON R","KAT R"};
    for(size_t i=0;i<4;++i)in.lanes.push_back({names[i],taiko_rim(i)?0xffce8532:0xff464ce3});
    if(mode==19){
      // Alternate hands, with successive strikes alternating face/rim.
      constexpr std::array<size_t,8> pattern{1,2,0,3,1,2,0,3};
      const auto latest=now/65;
      for(auto n=std::max<Time>(0,latest-15);n<=latest;++n){
        auto& lane=in.lanes[pattern[size_t(n)%pattern.size()]];
        lane.prior_press=lane.pressed;lane.pressed=n*65;
      }
      for(auto& lane:in.lanes)lane.down=lane.pressed>=0&&now-lane.pressed<32;
    }else{
      const auto beat=now/440,at=beat*440;
      for(size_t i=0;i<4;++i)if(beat%3==2||(beat%3==0?!taiko_rim(i):taiko_rim(i))){
        in.lanes[i].pressed=at;in.lanes[i].down=now-at<110;
      }
    }
  }
  render_companion(ctx,c,in,now,0,true,mode==5,"Sans",width,height);
  cairo_destroy(ctx);cairo_surface_flush(surface);cairo_surface_destroy(surface);
  return image;
}
class Preview final:public QWidget{
public:
  Character character;
  int mode=3;
  ControllerAppearance appearance=ControllerAppearance::automatic;
  ControllerFinish finish=ControllerFinish::classic;
  QElapsedTimer elapsed;
  std::optional<QPointF> pointer;
  bool touch=false;
  void set_mode(int n){mode=n;pointer.reset();touch=false;elapsed.restart();update();}
  Preview(){setMouseTracking(true);setMinimumSize(310,280);elapsed.start();setObjectName("jkpsWorkshopPreview");}
protected:
  void sample_pointer(QMouseEvent* event){
    if(mode!=7&&mode!=8)return;
    auto fitted=QSize(360,320);fitted.scale(size(),Qt::KeepAspectRatio);
    if(fitted.width()<1||fitted.height()<1)return;
    const double x=(event->position().x()-(width()-fitted.width())*.5)*360/fitted.width();
    const double y=(event->position().y()-(height()-fitted.height())*.5)*320/fitted.height();
    pointer=QPointF(std::clamp((x-194)/140,0.,1.),std::clamp((y-218)/68,0.,1.));
    touch=event->buttons().testFlag(Qt::LeftButton);update();
  }
  void mouseMoveEvent(QMouseEvent* event)override{sample_pointer(event);}
  void mousePressEvent(QMouseEvent* event)override{sample_pointer(event);}
  void mouseReleaseEvent(QMouseEvent* event)override{sample_pointer(event);}
  void leaveEvent(QEvent* event)override{pointer.reset();touch=false;update();QWidget::leaveEvent(event);}
  void paintEvent(QPaintEvent*)override{
    QPainter p(this);
    constexpr int tile=16;
    auto base=palette().color(QPalette::Base),alt=palette().color(QPalette::AlternateBase);
    if(base==alt)alt=base.lighter(120);
    for(int y=0;y<height();y+=tile)for(int x=0;x<width();x+=tile)
      p.fillRect(x,y,tile,tile,((x/tile+y/tile)%2)?base:alt);
    auto size=QSize(360,320);size.scale(this->size(),Qt::KeepAspectRatio);
    auto im=preview(character,mode,elapsed.elapsed(),size.width(),size.height(),pointer,touch,appearance,finish);
    p.drawImage(QPoint((width()-size.width())/2,(height()-size.height())/2),im);
  }
};
QByteArray read_bounded(QString path,qint64 max){
  QFile f(path);if(!f.open(QIODevice::ReadOnly)||f.size()>max||f.size()<1)return {};
  auto bytes=f.read(max+1);return bytes.size()<=max?bytes:QByteArray{};
}
bool save_recipe(QString path,const CharacterRecipe& r){
  auto bytes=encode_recipe(r);
  if(!decode_recipe(bytes))return false;
  QSaveFile f(path);return f.open(QIODevice::WriteOnly)&&f.write(bytes)==bytes.size()&&f.commit();
}
QString library_dir(){return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)+"/jkps/characters";}
}
std::optional<CharacterRecipe> character_workshop(CharacterRecipe initial,QWidget* parent,bool standalone){
  QDialog dlg(parent);dlg.setWindowTitle("Beatprint Character Workshop");dlg.setObjectName("jkpsCharacterWorkshop");
  dlg.resize(910,660);dlg.setMinimumSize(700,480);
  CharacterRecipe draft=std::move(initial);
  std::vector<CharacterRecipe> history,redo_history;
  auto* root=new QVBoxLayout(&dlg);
  auto* header=new QLabel("Character workshop · local, deterministic and portable");
  QFont heading=header->font();heading.setBold(true);heading.setPointSize(heading.pointSize()+2);header->setFont(heading);root->addWidget(header);
  auto* split=new QHBoxLayout;root->addLayout(split,1);
  auto* left=new QVBoxLayout;split->addLayout(left,1);
  auto* view=new Preview;left->addWidget(view,1);
  auto* pose=new QComboBox;pose->setObjectName("jkpsWorkshopPose");
  pose->addItems({"Idle","Left input","Right input","Alternating taps","Chord","Sleep",
    "Individual fingers","Mouse aiming","Tablet aiming","Combo milestone","Miss","Slider break","Break period","Results","Drum strikes","Guitar strumming","Arcade buttons","Rotary controls","Turntable scratch","Drum roll","Drum chords"});
  pose->setCurrentIndex(3);left->addWidget(pose);
  auto* controller_row=new QHBoxLayout;left->addLayout(controller_row);
  auto* geometry=new QComboBox;geometry->setObjectName("jkpsWorkshopControllerGeometry");
  geometry->addItems({"Automatic","Separate grid","Expanded instrument","Taiko drum"});
  controller_row->addWidget(geometry,1);
  auto* finish=new QComboBox;finish->setObjectName("jkpsWorkshopControllerFinish");
  finish->addItems({"Classic","Pearl","Neon"});controller_row->addWidget(finish,1);
  QObject::connect(geometry,&QComboBox::currentIndexChanged,&dlg,[&](int n){
    view->appearance=static_cast<ControllerAppearance>(n);view->update();
  });
  QObject::connect(finish,&QComboBox::currentIndexChanged,&dlg,[&](int n){
    view->finish=static_cast<ControllerFinish>(n);view->update();
  });
  auto* preview_hint=new QLabel("Synthetic preview only");preview_hint->setWordWrap(true);left->addWidget(preview_hint);
  QObject::connect(pose,&QComboBox::currentIndexChanged,&dlg,[&](int n){
    view->set_mode(n);
    preview_hint->setText(n==7||n==8?"Move over the preview to aim; hold left click for simulated contact.":"Synthetic preview only");
  });
  auto* gallery=new QListWidget;gallery->setObjectName("jkpsCharacterGallery");gallery->setViewMode(QListView::IconMode);
  gallery->setIconSize(QSize(88,78));gallery->setGridSize(QSize(111,105));gallery->setResizeMode(QListView::Adjust);
  gallery->setMovement(QListView::Static);gallery->setMaximumHeight(222);gallery->setWordWrap(true);
  for(const auto& item:character_presets){
    auto c=make_character(item.id,"",false,item.coat,item.eyes,"auto","auto");
    auto* row=new QListWidgetItem(QIcon(QPixmap::fromImage(preview(c,0,350,88,78))),QString::fromUtf8(item.name));
    row->setData(Qt::UserRole,item.id);gallery->addItem(row);
  }
  left->addWidget(new QLabel("Built-in characters · click to try"));left->addWidget(gallery);
  auto* pane=new QScrollArea;pane->setWidgetResizable(true);split->addWidget(pane,1);
  auto* contents=new QWidget;pane->setWidget(contents);auto* right=new QVBoxLayout(contents);
  auto* form=new QFormLayout;right->addLayout(form);
  auto* name=new QLineEdit;name->setMaxLength(80);name->setObjectName("jkpsRecipeName");form->addRow("Name",name);
  auto* seed_row=new QWidget;auto* seed_layout=new QHBoxLayout(seed_row);seed_layout->setContentsMargins(0,0,0,0);
  auto* seed=new QLineEdit("1");seed->setMaxLength(128);seed->setPlaceholderText("Name or number");seed_layout->addWidget(seed);
  auto* generate=new QPushButton("Generate");seed_layout->addWidget(generate);auto* shuffle=new QPushButton("Shuffle");seed_layout->addWidget(shuffle);form->addRow("Seed",seed_row);
  auto* species=new QComboBox;species->setObjectName("jkpsWorkshopSpecies");for(auto n:{"Cat","Rabbit","Fox","Bear","Frog","Axolotl","Robot"})species->addItem(n);form->addRow("Species",species);
  auto* marking=new QComboBox;marking->addItems({"None","Blaze","Spots","Stripes"});form->addRow("Marking",marking);
  auto* accessory=new QComboBox;accessory->addItems({"None","Bow","Headphones","Antenna"});form->addRow("Accessory",accessory);
  struct ColorControl{uint32_t Character::*field;QPushButton* pick;QPushButton* inherit;};
  std::vector<ColorControl> colors;
  struct NumberControl{double Character::*field;QDoubleSpinBox* input;};
  std::vector<NumberControl> numbers;
  auto* undo=new QPushButton("Undo");auto* redo=new QPushButton("Redo");
  std::function<void()> sync;
  auto change=[&](CharacterRecipe next){
    if(next==draft)return;
    if(history.size()>=40)history.erase(history.begin());
    history.push_back(draft);redo_history.clear();draft=std::move(next);sync();
  };
  auto color_field=[&](const char* label,uint32_t Character::*field,bool inherited){
    auto* row=new QWidget;auto* h=new QHBoxLayout(row);h->setContentsMargins(0,0,0,0);
    auto* pick=new QPushButton;h->addWidget(pick,1);QPushButton* reset=nullptr;
    if(inherited){reset=new QPushButton("Inherit");h->addWidget(reset);QObject::connect(reset,&QPushButton::clicked,&dlg,[&,field]{auto next=draft;next.character.*field=0;change(next);});}
    QObject::connect(pick,&QPushButton::clicked,&dlg,[&,field]{
      const auto value=draft.character.*field;
      auto c=QColorDialog::getColor(unpack(value?value:draft.character.coat),&dlg,"Choose component color");
      if(c.isValid()){auto next=draft;next.character.*field=pack(c);change(next);}
    });
    colors.push_back({field,pick,reset});form->addRow(label,row);
  };
  color_field("Head / base coat",&Character::coat,false);color_field("Eyes",&Character::eyes,false);
  color_field("Accent",&Character::accent,false);color_field("Body",&Character::body,true);
  color_field("Belly",&Character::belly,true);color_field("Ear / gill interior",&Character::ear,true);
  color_field("Paws",&Character::paw,true);color_field("Tail",&Character::tail,true);
  auto number_field=[&](const char* label,double Character::*field,double lo,double hi,double step,int decimals){
    auto* v=new QDoubleSpinBox;v->setDecimals(decimals);v->setRange(lo,hi);v->setSingleStep(step);v->setKeyboardTracking(false);form->addRow(label,v);
    numbers.push_back({field,v});QObject::connect(v,&QDoubleSpinBox::valueChanged,&dlg,[&,field](double val){auto next=draft;next.character.*field=val;change(next);});
  };
  number_field("Head width",&Character::head_width,.8,1.2,.02,2);
  number_field("Ear size",&Character::ear_size,.7,1.15,.05,2);
  number_field("Body width",&Character::body_width,.75,1.3,.05,2);
  number_field("Paw size",&Character::paw_size,.75,1.3,.05,2);
  number_field("Tail thickness / size",&Character::tail_size,.65,1.3,.05,2);
  number_field("Accessory X",&Character::accessory_x,-40,40,1,1);
  number_field("Accessory Y",&Character::accessory_y,-30,30,1,1);
  number_field("Accessory scale",&Character::accessory_scale,.5,1.3,.05,2);
  number_field("Accessory rotation",&Character::accessory_rotation,-45,45,5,1);
  right->addStretch();
  sync=[&]{
    {QSignalBlocker a(name),b(species),c(marking),e(accessory);
     name->setText(draft.name);species->setCurrentIndex(int(draft.character.species));
     marking->setCurrentIndex(int(draft.character.marking));accessory->setCurrentIndex(int(draft.character.accessory));}
    for(auto& v:numbers){QSignalBlocker block(v.input);v.input->setValue(draft.character.*v.field);}
    for(auto& v:colors){
      auto value=draft.character.*v.field;auto c=unpack(value?value:draft.character.coat);
      QPixmap swatch(18,18);swatch.fill(c);
      v.pick->setIcon(QIcon(swatch));v.pick->setText(value?c.name(QColor::HexRgb):"Inherited");
      if(v.inherit)v.inherit->setEnabled(value!=0);
    }
    undo->setEnabled(!history.empty());redo->setEnabled(!redo_history.empty());
    view->character=draft.character;view->update();
  };
  QObject::connect(name,&QLineEdit::editingFinished,&dlg,[&]{if(name->text().trimmed().isEmpty()){sync();return;}auto next=draft;next.name=name->text().trimmed();change(next);});
  QObject::connect(species,&QComboBox::currentIndexChanged,&dlg,[&](int i){auto next=draft;next.character.species=Species(i);change(next);});
  QObject::connect(marking,&QComboBox::currentIndexChanged,&dlg,[&](int i){auto next=draft;next.character.marking=Marking(i);change(next);});
  QObject::connect(accessory,&QComboBox::currentIndexChanged,&dlg,[&](int i){auto next=draft;next.character.accessory=Accessory(i);change(next);});
  auto generate_seed=[&]{auto next=draft;next.character=make_character("seeded",seed->text().toUtf8().toStdString(),false,0,0,"auto","auto");change(next);};
  QObject::connect(generate,&QPushButton::clicked,&dlg,generate_seed);
  QObject::connect(shuffle,&QPushButton::clicked,&dlg,[&]{seed->setText(QString::number(QRandomGenerator::global()->generate64(),16));generate_seed();});
  QObject::connect(gallery,&QListWidget::itemClicked,&dlg,[&](QListWidgetItem* row){
    for(const auto& item:character_presets)if(row->data(Qt::UserRole).toString()==item.id)
      change({QString::fromUtf8(item.name),make_character(item.id,"",false,item.coat,item.eyes,"auto","auto")});
  });
  QObject::connect(undo,&QPushButton::clicked,&dlg,[&]{if(history.empty())return;redo_history.push_back(draft);draft=history.back();history.pop_back();sync();});
  QObject::connect(redo,&QPushButton::clicked,&dlg,[&]{if(redo_history.empty())return;history.push_back(draft);draft=redo_history.back();redo_history.pop_back();sync();});
  auto* actions=new QHBoxLayout;root->addLayout(actions);
  actions->addWidget(undo);actions->addWidget(redo);
  auto* load=new QPushButton("Open recipe…");auto* save=new QPushButton("Export recipe…");
  auto* import=new QPushButton("KuroCat colors…");auto* library=new QPushButton("Library…");auto* store=new QPushButton("Save to library");
  auto* photo=new QPushButton("Photo colors…");
  for(auto* button:{load,save,import,photo,library,store})actions->addWidget(button);
  auto* info=new QLabel("Preview uses synthetic inputs. Changes reach the OBS source only on Apply.");
  if(standalone)info->setText("Export a .jkps-character recipe, then open it in the OBS companion's Character workshop.");
  info->setWordWrap(true);root->addWidget(info);
  QObject::connect(load,&QPushButton::clicked,&dlg,[&]{
    auto path=QFileDialog::getOpenFileName(&dlg,"Open character",QString(),"Beatprint characters (*.jkps-character)");
    if(path.isEmpty())return;
    auto loaded=decode_recipe(read_bounded(path,16384));
    if(!loaded){info->setText("Invalid or unsupported character recipe. No changes made.");return;}
    change(*loaded);info->setText("Recipe opened.");
  });
  QObject::connect(save,&QPushButton::clicked,&dlg,[&]{
    auto path=QFileDialog::getSaveFileName(&dlg,"Export character",QString(),"Beatprint characters (*.jkps-character)");
    if(path.isEmpty())return;
    const bool appended=!path.endsWith(".jkps-character");
    if(appended)path+=".jkps-character";
    // QFileDialog confirms overwrite before extension normalization only.
    if(appended&&QFile::exists(path)&&QMessageBox::question(&dlg,"Replace recipe?","Replace the existing recipe?")!=QMessageBox::Yes)return;
    info->setText(save_recipe(path,draft)?"Recipe exported.":"Could not save recipe.");
  });
  QObject::connect(import,&QPushButton::clicked,&dlg,[&]{
    auto path=QFileDialog::getOpenFileName(&dlg,"Import KuroCat palette",QString(),"KuroCat skins (*.kurocat)");
    if(path.isEmpty())return;
    auto loaded=import_kurocat_palette(read_bounded(path,2*1024*1024));
    if(!loaded){info->setText("Unsupported or invalid KuroCat palette.");return;}
    if(QMessageBox::question(&dlg,"Palette only","Import supported opaque palette colors into our cat rig? Geometry, artwork, textures, markings and accessories are not converted.")!=QMessageBox::Yes)return;
    change(*loaded);info->setText("KuroCat palette imported (partial conversion).");
  });
  QObject::connect(photo,&QPushButton::clicked,&dlg,[&]{
    auto path=QFileDialog::getOpenFileName(&dlg,"Choose a cropped pet photo or transparent drawing",QString(),"Images (*.png *.jpg *.jpeg *.webp)");
    if(path.isEmpty())return;
    auto palette=decode_photo_palette(read_bounded(path,8*1024*1024));
    if(!palette){info->setText("Unable to extract colors: unsupported, empty or oversized image.");return;}
    auto next=draft;next.character.coat=palette->coat;next.character.body=palette->coat;
    next.character.belly=palette->secondary;
    change(next);info->setText("Photo colors applied to draft. Crop to the pet for better results; no automatic segmentation or markings.");
  });
  QObject::connect(store,&QPushButton::clicked,&dlg,[&]{
    auto folder=library_dir();
    if(!QDir().mkpath(folder)){info->setText("Unable to create local character library.");return;}
    auto hash=QCryptographicHash::hash(encode_recipe(draft),QCryptographicHash::Sha256).toHex();
    auto path=folder+"/"+QString::fromLatin1(hash)+".jkps-character";
    info->setText(save_recipe(path,draft)?"Saved to local character library.":"Library save failed.");
  });
  QObject::connect(library,&QPushButton::clicked,&dlg,[&]{
    QDialog picker(&dlg);picker.setWindowTitle("Local character library");picker.resize(620,400);
    auto* box=new QVBoxLayout(&picker);auto* search=new QLineEdit;search->setPlaceholderText("Search character names");box->addWidget(search);
    auto* list=new QListWidget;list->setViewMode(QListView::IconMode);list->setIconSize(QSize(96,85));list->setGridSize(QSize(140,115));list->setMovement(QListView::Static);list->setResizeMode(QListView::Adjust);box->addWidget(list);
    QDir folder(library_dir());int count=0;
    for(const auto& file:folder.entryInfoList({"*.jkps-character"},QDir::Files|QDir::NoSymLinks,QDir::Time)){
      if(count++>=128)break;
      auto raw=read_bounded(file.absoluteFilePath(),16384);auto r=decode_recipe(raw);if(!r)continue;
      auto* item=new QListWidgetItem(QIcon(QPixmap::fromImage(preview(r->character,0,350,96,85))),r->name);
      item->setData(Qt::UserRole,raw);list->addItem(item);
    }
    QObject::connect(search,&QLineEdit::textChanged,&picker,[&](const QString& t){for(int i=0;i<list->count();++i)list->item(i)->setHidden(!list->item(i)->text().contains(t,Qt::CaseInsensitive));});
    QObject::connect(list,&QListWidget::itemDoubleClicked,&picker,[&](QListWidgetItem* i){if(auto r=decode_recipe(i->data(Qt::UserRole).toByteArray())){change(*r);picker.accept();}});
    box->addWidget(new QLabel("Double-click a saved character to edit. Up to 128 recent recipes are shown."));
    picker.exec();
  });
  auto* buttons=new QDialogButtonBox(standalone?QDialogButtonBox::Close:(QDialogButtonBox::Ok|QDialogButtonBox::Cancel));
  if(!standalone)buttons->button(QDialogButtonBox::Ok)->setText("Apply character");
  root->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  QTimer timer;QObject::connect(&timer,&QTimer::timeout,&dlg,[&]{if(view->isVisible()&&QApplication::activeModalWidget()==&dlg)view->update();});
  sync();timer.start(66);
  if(dlg.exec()==QDialog::Accepted)return draft;
  return {};
}
}
