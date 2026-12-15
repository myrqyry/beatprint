#include "layout_editor.hpp"
#include "companion.hpp"
#include "device_identity.hpp"
#include "event_input.hpp"
#include <obs-nix-platform.h>
#include "svg_settings.hpp"
#include "gamepad_input.hpp"
#include <QApplication>
#include <QColorDialog>
#include <QCheckBox>
#include <QFileDialog>
#include <QImage>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QScreen>
#include <QSignalBlocker>
#include <QShortcut>
#include <QKeySequence>
#include <QSpinBox>
#include <QThread>
#include <QVBoxLayout>
#include <obs.h>
#include <memory>
#include <cstdio>
#include <QTimer>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QFileInfo>
#include <QFile>
#include "x11_input.hpp"
#undef None
#undef KeyPress
#undef KeyRelease
#undef FocusIn
#undef FocusOut
#include <cmath>
namespace jkps {
static QString finger_name(int value){
  return value>=0&&value<8?QString("%1%2").arg(value<4?"L":"R").arg(value%4+1):QString("Auto");
}
static std::string serialize_fingers(std::vector<int> values){
  while(!values.empty()&&values.back()==-1)values.pop_back();
  QStringList tokens;for(int v:values)tokens.append(finger_name(v));
  return tokens.join(',').toStdString();
}
static QColor color_of(uint32_t c){return QColor(c&255,(c>>8)&255,(c>>16)&255,c>>24);}
static uint32_t color_value(QColor c){return uint32_t(c.red())|(uint32_t(c.green())<<8)|(uint32_t(c.blue())<<16)|(uint32_t(c.alpha())<<24);}
static bool edit_artwork(SvgSpec& spec,uint32_t accent,QWidget* parent){
  QDialog dialog(parent);dialog.setWindowTitle("SVG key artwork");dialog.setObjectName("jkpsSvgEditor");
  auto* root=new QVBoxLayout(&dialog);
  auto* description=new QLabel("Choose local SVGs for the idle and pressed states. Empty pressed artwork reuses idle. Missing or invalid artwork falls back to the normal keycap.");
  description->setWordWrap(true);root->addWidget(description);
  auto* form=new QFormLayout;root->addLayout(form);
  auto field=[&](const char* title,const char* object,const std::string& initial){
    auto* row=new QHBoxLayout;
    auto* path=new QLineEdit(QString::fromStdString(initial));path->setObjectName(object);
    path->setPlaceholderText("No SVG selected");path->setClearButtonEnabled(true);
    auto* browse=new QPushButton("Browse…");
    QObject::connect(browse,&QPushButton::clicked,&dialog,[&,path]{
      auto picked=QFileDialog::getOpenFileName(&dialog,"Select SVG artwork",path->text(),"SVG files (*.svg);;All files (*)");
      if(!picked.isEmpty())path->setText(picked);
    });
    row->addWidget(path,1);row->addWidget(browse);form->addRow(title,row);return path;
  };
  auto* idle=field("Idle SVG","jkpsSvgIdle",spec.idle);
  auto* pressed=field("Pressed SVG","jkpsSvgPressed",spec.pressed);
  auto* mode=new QComboBox;mode->setObjectName("jkpsSvgMode");
  mode->addItem("Icon inside keycap");mode->addItem("Replace entire keycap");mode->setCurrentIndex(spec.replace?1:0);
  form->addRow("Artwork mode",mode);
  auto* tint=new QCheckBox("Tint with idle text / pressed accent (icon contrast adjusted)");tint->setObjectName("jkpsSvgTint");tint->setChecked(spec.tint);form->addRow(tint);
  auto* label=new QCheckBox("Show text label over / below artwork");label->setObjectName("jkpsSvgLabel");label->setChecked(spec.label);form->addRow(label);
  auto* previews=new QHBoxLayout;
  auto preview=[&](const char* caption){
    auto* col=new QVBoxLayout;auto* title=new QLabel(caption);title->setAlignment(Qt::AlignCenter);col->addWidget(title);
    auto* view=new QLabel;view->setFixedSize(144,90);view->setAlignment(Qt::AlignCenter);
    view->setFrameShape(QFrame::StyledPanel);col->addWidget(view,0,Qt::AlignHCenter);previews->addLayout(col);return view;
  };
  auto* idle_view=preview("Idle");auto* press_view=preview("Pressed");root->addLayout(previews);
  auto redraw=[&]{
    auto i=load_svg(idle->text().toStdString(),136,82);
    auto p=pressed->text().isEmpty()?i:load_svg(pressed->text().toStdString(),136,82);
    if(!p)p=i;
    auto show=[&](QLabel* view,const SvgImage& image,uint32_t color){
      if(!image){view->setPixmap(QPixmap{});view->setText("Default keycap");return;}
      auto* surface=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,136,82);
      auto* c=cairo_create(surface);
      draw_svg(c,image,0,0,136,82,tint->isChecked()?std::optional<uint32_t>(color):std::nullopt);
      cairo_destroy(c);cairo_surface_flush(surface);
      QImage bitmap(cairo_image_surface_get_data(surface),136,82,cairo_image_surface_get_stride(surface),QImage::Format_ARGB32_Premultiplied);
      view->setPixmap(QPixmap::fromImage(bitmap.copy()));cairo_surface_destroy(surface);
    };
    show(idle_view,i,color_value(parent->palette().color(QPalette::Text)));
    show(press_view,p,accent);
  };
  QObject::connect(idle,&QLineEdit::editingFinished,&dialog,redraw);
  QObject::connect(pressed,&QLineEdit::editingFinished,&dialog,redraw);
  QObject::connect(tint,&QCheckBox::toggled,&dialog,[&](bool){redraw();});
  auto* refresh=new QPushButton("Refresh preview");root->addWidget(refresh,0,Qt::AlignHCenter);
  QObject::connect(refresh,&QPushButton::clicked,&dialog,redraw);
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);root->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  redraw();dialog.resize(540,350);
  if(dialog.exec()!=QDialog::Accepted)return false;
  spec.idle=idle->text().toStdString();spec.pressed=pressed->text().toStdString();
  spec.replace=mode->currentIndex()==1;spec.tint=tint->isChecked();spec.label=label->isChecked();
  return true;
}
LayoutCanvas::LayoutCanvas(LayoutDraft& d,QWidget* parent):QWidget(parent),draft(d){
  setObjectName("jkpsLayoutCanvas");
  setMinimumSize(320,180);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
  setFocusPolicy(Qt::StrongFocus);
  setAccessibleName("Input layout grid; drag keys or use arrow keys to move selected key");
}
double LayoutCanvas::cell()const{return std::max(1.,std::min((width()-16.)/16.,(height()-16.)/8.));}
QPointF LayoutCanvas::origin()const{return {(width()-cell()*16)/2,(height()-cell()*8)/2};}
QRectF LayoutCanvas::key_rect(Slot s)const{
  auto p=origin()+QPointF(s.x*cell(),s.y*cell());
  return QRectF(p,QSizeF(s.span*cell(),cell())).adjusted(2,2,-2,-2);
}
void LayoutCanvas::select(int i){selected=i;dragging=false;ghost.reset();update();}
void LayoutCanvas::paintEvent(QPaintEvent*){
  QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
  auto pal=palette();p.fillRect(rect(),pal.color(QPalette::Base));
  const auto o=origin();const auto c=cell();
  auto grid=pal.color(QPalette::Text);grid.setAlpha(25);
  p.setPen(grid);
  for(int i=0;i<=16;++i)p.drawLine(QPointF(o.x()+i*c,o.y()),QPointF(o.x()+i*c,o.y()+8*c));
  for(int i=0;i<=8;++i)p.drawLine(QPointF(o.x(),o.y()+i*c),QPointF(o.x()+16*c,o.y()+i*c));
  for(size_t i=0;i<draft.slots.size();++i){
    auto r=key_rect(draft.slots[i]);
    auto accent=color_of(draft.colors[i].value_or(draft.accent));accent.setAlpha(255);
    auto base=pal.color(QPalette::Button);
    p.setBrush(base);p.setPen(QPen(int(i)==selected?pal.color(QPalette::Highlight):accent,int(i)==selected?2:1));
    p.drawRoundedRect(r,5,5);
    p.setPen(pal.color(QPalette::ButtonText));
    auto label=QString::fromStdString(draft.bindings[i].label);
    const bool show_finger=draft.finger_assignments&&i<draft.fingers.size()&&r.height()>=30;
    p.drawText(r.adjusted(3,1,-3,show_finger?-13:-1),Qt::AlignCenter,p.fontMetrics().elidedText(label,Qt::ElideRight,int(r.width())-6));
    if(show_finger){
      p.save();auto font=p.font();font.setPixelSize(10);p.setFont(font);
      p.setPen(accent);p.drawText(r.adjusted(2,0,-2,-1),Qt::AlignBottom|Qt::AlignHCenter,finger_name(draft.fingers[i]));p.restore();
    }
  }
  if(ghost && selected>=0){
    bool valid=can_place(draft.slots,size_t(selected),*ghost);
    QColor c=valid?pal.color(QPalette::Highlight):QColor(210,70,70);
    c.setAlpha(100);p.setBrush(c);p.setPen(QPen(c,2));p.drawRoundedRect(key_rect(*ghost),5,5);
  }
}
void LayoutCanvas::mousePressEvent(QMouseEvent* e){
  if(e->button()!=Qt::LeftButton)return;
  for(size_t i=0;i<draft.slots.size();++i)if(key_rect(draft.slots[i]).contains(e->position())){
    select(int(i));if(selection_changed)selection_changed(selected);
    const auto s=draft.slots[i];grab=e->position()-origin()-QPointF(s.x*cell(),s.y*cell());
    if(!draft.finger_only){dragging=true;ghost=s;}setFocus();update();return;
  }
}
void LayoutCanvas::mouseMoveEvent(QMouseEvent* e){
  if(!dragging || selected<0)return;
  auto pos=(e->position()-origin()-grab)/cell();
  auto s=draft.slots[size_t(selected)];
  s.x=qRound(pos.x());s.y=qRound(pos.y());ghost=s;update();
}
void LayoutCanvas::mouseReleaseEvent(QMouseEvent* e){
  if(e->button()!=Qt::LeftButton || !dragging)return;
  mouseMoveEvent(e);dragging=false;
  bool moved=ghost && selected>=0 &&
    (ghost->x!=draft.slots[size_t(selected)].x || ghost->y!=draft.slots[size_t(selected)].y);
  bool ok=ghost && selected>=0 && move_slot(draft.slots,size_t(selected),*ghost);
  ghost.reset();
  if(ok && moved){draft.automatic=false;if(layout_changed)layout_changed();}
  if(drop_finished)drop_finished(ok);
  update();
}
void LayoutCanvas::keyPressEvent(QKeyEvent* e){
  if(draft.finger_only||selected<0 || size_t(selected)>=draft.slots.size()){QWidget::keyPressEvent(e);return;}
  auto s=draft.slots[size_t(selected)];
  switch(e->key()){
    case Qt::Key_Left:--s.x;break;case Qt::Key_Right:++s.x;break;
    case Qt::Key_Up:--s.y;break;case Qt::Key_Down:++s.y;break;
    default:QWidget::keyPressEvent(e);return;
  }
  bool ok=move_slot(draft.slots,size_t(selected),s);
  if(ok){draft.automatic=false;if(layout_changed)layout_changed();}
  if(drop_finished)drop_finished(ok);
  update();
}
namespace {
std::string captured_key(const QKeyEvent* event){
  if(event->nativeVirtualKey()){
    if(const char* sym=XKeysymToString(event->nativeVirtualKey()))return sym;
  }
  const int k=event->key();
  if(k>=Qt::Key_A&&k<=Qt::Key_Z)return std::string(1,char('a'+k-Qt::Key_A));
  if(k>=Qt::Key_0&&k<=Qt::Key_9)return (event->modifiers()&Qt::KeypadModifier?"KP_":"")+std::string(1,char('0'+k-Qt::Key_0));
  if(k>=Qt::Key_F1&&k<=Qt::Key_F35)return "F"+std::to_string(k-Qt::Key_F1+1);
  switch(k){
    case Qt::Key_Space:return "space";case Qt::Key_Return:return "Return";case Qt::Key_Enter:return "KP_Enter";
    case Qt::Key_Shift:return "Shift_L";case Qt::Key_Control:return "Control_L";case Qt::Key_Alt:return "Alt_L";
    case Qt::Key_Left:return "Left";case Qt::Key_Right:return "Right";case Qt::Key_Up:return "Up";case Qt::Key_Down:return "Down";
    case Qt::Key_Tab:return "Tab";case Qt::Key_Backspace:return "BackSpace";case Qt::Key_Delete:return "Delete";
    case Qt::Key_Home:return "Home";case Qt::Key_End:return "End";case Qt::Key_PageUp:return "Page_Up";case Qt::Key_PageDown:return "Page_Down";
    case Qt::Key_Semicolon:return "semicolon";case Qt::Key_Comma:return "comma";case Qt::Key_Period:return "period";
    case Qt::Key_Minus:return "minus";case Qt::Key_Equal:return "equal";case Qt::Key_Slash:return "slash";
    default:return {};
  }
}
std::string binding_identity(const std::string& input,Display* display,bool physical){
  if(is_pad_name(input)){
    auto pad=parse_pad(input);
    if(pad)return std::string(pad->axis?"axis:":"button:")+std::to_string(pad->number)+":"+std::to_string(pad->direction);
    return {};
  }
  if(physical){
    auto code=event_binding(input);
    if(!code)return {};
    return std::string("event:")+std::to_string(code->type)+":"+std::to_string(code->code)+":"+std::to_string(code->direction);
  }
  const auto code=resolve_x11_binding(display,input);
  if(!code.value)return {};
  return std::string(code.mouse?"mouse:":"key:")+std::to_string(code.value);
}
class InputCapture final:public QDialog {
  int fd=-1;
  QTimer poll;
  QLabel* status;
  int threshold;
  bool physical_keys;
  std::array<bool,256> axis_armed{};
  std::array<bool,256> button_armed{};
  void finish(std::string input){if(input.empty())return;value=std::move(input);accept();}
public:
  std::string value;
  InputCapture(int device,const std::string& path,int percent,bool physical,QWidget* parent):QDialog(parent),threshold(32767*std::clamp(percent,20,95)/100),physical_keys(physical){
    setObjectName("jkpsInputCapture");setWindowTitle("Bind input");setFocusPolicy(Qt::StrongFocus);
    auto* root=new QVBoxLayout(this);
    auto* label=new QLabel("Press a key, click inside this window, scroll, or move a controller input. Escape cancels.");label->setWordWrap(true);root->addWidget(label);
    status=new QLabel;status->setWordWrap(true);root->addWidget(status);
    auto identity=resolve_input("/dev/input",pad_selection(device,path),InputKind::Joystick);
    if(identity){
      fd=::open(identity->node.c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
      if(!identity->matches(fd)){if(fd>=0)::close(fd);fd=-1;}
    }
    if(fd>=0){
      char name[128]={};ioctl(fd,JSIOCGNAME(sizeof name-1),name);
      status->setText(QString("Controller %1").arg(QString::fromLocal8Bit(name)));
      axis_armed.fill(true);button_armed.fill(true);
      connect(&poll,&QTimer::timeout,this,[this]{
        for(int i=0;i<256;++i){
          js_event e{};auto n=::read(fd,&e,sizeof e);
          if(n!=sizeof e){
            if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR))return;
            poll.stop();status->setText("Controller disconnected. Keyboard and mouse still available.");return;
          }
          const bool init=(e.type&JS_EVENT_INIT)!=0;
          const auto type=e.type&~JS_EVENT_INIT;
          if(type==JS_EVENT_AXIS){
            const int v=e.value;
            if(std::abs(v)<threshold/2)axis_armed[e.number]=true;
            if(init){axis_armed[e.number]=std::abs(v)<threshold/2;continue;}
            if(axis_armed[e.number]&&std::abs(v)>=threshold){finish("PadAxis"+std::to_string(e.number)+(v>0?"+":"-"));return;}
          }else if(type==JS_EVENT_BUTTON){
            if(init){button_armed[e.number]=!e.value;continue;}
            if(!e.value)button_armed[e.number]=true;
            else if(button_armed[e.number]){finish("Pad"+std::to_string(e.number));return;}
          }
        }
      });poll.start(20);
    }else status->setText(QString("Selected controller unavailable; keyboard and mouse remain available."));
    auto* cancel=new QPushButton("Cancel");cancel->setFocusPolicy(Qt::NoFocus);root->addWidget(cancel,0,Qt::AlignRight);
    connect(cancel,&QPushButton::clicked,this,&QDialog::reject);resize(370,145);setFocus();
  }
  ~InputCapture()override{poll.stop();if(fd>=0)::close(fd);}
protected:
  bool focusNextPrevChild(bool)override{return false;}
  void keyPressEvent(QKeyEvent* e)override{
    if(e->key()==Qt::Key_Escape){reject();return;}
    if(!e->isAutoRepeat()){
      // Qt's XCB and Wayland XKB scan codes are evdev code + 8.
      const auto platform=QApplication::platformName();
      if(physical_keys&&(platform=="xcb"||platform.startsWith("wayland"))&&e->nativeScanCode()>8){
        const auto code=e->nativeScanCode()-8;
        if(code<=KEY_MAX)if(auto* name=libevdev_event_code_get_name(EV_KEY,code);name&&std::string_view(name).starts_with("KEY_")){
          finish(name);return;
        }
      }
      finish(captured_key(e));
    }
    e->accept();
  }
  void mousePressEvent(QMouseEvent* e)override{
    switch(e->button()){
      case Qt::LeftButton:finish("Mouse1");break;case Qt::RightButton:finish("Mouse2");break;
      case Qt::MiddleButton:finish("Mouse3");break;case Qt::BackButton:finish("Mouse4");break;
      case Qt::ForwardButton:finish("Mouse5");break;default:break;
    }e->accept();
  }
  void wheelEvent(QWheelEvent* e)override{
    auto delta=e->angleDelta();
    if(delta.y())finish(delta.y()>0?"WheelUp":"WheelDown");
    else if(delta.x())finish(delta.x()>0?"WheelRight":"WheelLeft");
    e->accept();
  }
};
}
LayoutEditor::LayoutEditor(LayoutDraft d,QWidget* parent):QDialog(parent),draft(std::move(d)){
  draft.colors.resize(draft.bindings.size());
  draft.artwork.resize(draft.bindings.size());
  if(draft.finger_assignments)draft.fingers.resize(draft.bindings.size(),-1);
  setWindowTitle("Beatprint • Visual layout editor");setObjectName("jkpsLayoutEditor");
  setWindowModality(Qt::ApplicationModal);resize(800,500);
  auto* root=new QVBoxLayout(this);
  auto* intro=new QLabel(draft.finger_only?"Select a parent input to assign its finger. Parent bindings and layout are read-only.":
    "Drag inputs on the grid. Select a key to change its binding, label, width, accent or SVG artwork.");
  intro->setWordWrap(true);root->addWidget(intro);
  canvas=new LayoutCanvas(draft,this);root->addWidget(canvas,1);
  auto* controls=new QHBoxLayout;
  selector=new QComboBox;selector->setObjectName("jkpsSelectedInput");
  for(auto& b:draft.bindings)selector->addItem(QString::fromStdString(b.name));
  controls->addWidget(selector,1);
  span=new QSpinBox;span->setObjectName("jkpsKeySpan");span->setRange(1,16);span->setPrefix("Width ");controls->addWidget(span);
  label=new QLineEdit;label->setObjectName("jkpsKeyLabel");label->setPlaceholderText("Display label");
  label->setValidator(new QRegularExpressionValidator(QRegularExpression("[^,\\r\\n]*"),label));
  controls->addWidget(label,2);
  color=new QPushButton("Accent…");color->setObjectName("jkpsKeyAccent");controls->addWidget(color);
  inherit=new QPushButton("Inherit");inherit->setObjectName("jkpsInheritAccent");controls->addWidget(inherit);root->addLayout(controls);
  if(draft.finger_assignments){
    auto* row=new QHBoxLayout;
    row->addWidget(new QLabel("Finger"));
    finger=new QComboBox;finger->setObjectName("jkpsFingerAssignment");
    for(int value=-1;value<8;++value)finger->addItem(finger_name(value),value);
    finger->setToolTip("Auto follows deck side and lane order. An aiming hand is reserved at render time.");
    row->addWidget(finger,1);row->addStretch();root->addLayout(row);
    connect(finger,&QComboBox::currentIndexChanged,this,[this](int index){
      if(index<0||selected<0||size_t(selected)>=draft.fingers.size())return;
      draft.fingers[size_t(selected)]=finger->currentData().toInt();record();refresh();
    });
  }
  artwork=new QPushButton("SVG artwork…");artwork->setObjectName("jkpsKeyArtwork");
  root->addWidget(artwork,0,Qt::AlignLeft);
  connect(artwork,&QPushButton::clicked,this,[this]{
    if(selected<0)return;
    auto i=size_t(selected);
    if(edit_artwork(draft.artwork[i],draft.colors[i].value_or(draft.accent),this)){record();refresh();}
  });
  auto* device_row=new QHBoxLayout;
  auto* device_label=new QLabel("Controller");device_row->addWidget(device_label);
  device=new QComboBox;device->setObjectName("jkpsControllerDevice");
  for(int i=0;!draft.finger_only&&i<16;++i){
    const auto path=QString("/dev/input/js%1").arg(i);
    QFileInfo info(path);
    if(!info.exists()&&i!=draft.pad_index)continue;
    QFile sys(QString("/sys/class/input/js%1/device/name").arg(i));
    QString name;
    if(sys.open(QIODevice::ReadOnly))name=QString::fromLocal8Bit(sys.read(256)).trimmed();
    if(name.isEmpty())name=info.exists()?"Controller":"Not connected";
    device->addItem(QString("js%1 · %2%3").arg(i).arg(name,info.exists()&&!info.isReadable()?" (no read access)":""),i);
  }
  if(!draft.finger_only)for(auto& path:persistent_controllers())device->addItem(QString::fromStdString(path.substr(11)),QString::fromStdString(path));
  if(!draft.pad_path.empty()&&device->findData(QString::fromStdString(draft.pad_path))<0)
    device->addItem("Unavailable: "+QString::fromStdString(draft.pad_path),QString::fromStdString(draft.pad_path));
  device->setCurrentIndex(draft.pad_path.empty()?device->findData(draft.pad_index):device->findData(QString::fromStdString(draft.pad_path)));
  device->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  device->setMinimumContentsLength(15);device_row->addWidget(device,1);
  threshold=new QSpinBox;threshold->setObjectName("jkpsControllerThreshold");
  threshold->setRange(20,95);threshold->setValue(draft.pad_threshold);threshold->setSuffix("%");threshold->setPrefix("Axis threshold ");
  device_row->addWidget(threshold);root->addLayout(device_row);
  connect(device,&QComboBox::currentIndexChanged,this,[this]{if(device->currentIndex()>=0){auto selection=device->currentData();
    if(selection.typeId()==QMetaType::QString)draft.pad_path=selection.toString().toStdString();
    else{draft.pad_path.clear();draft.pad_index=selection.toInt();}
    record();refresh();}});
  connect(threshold,&QSpinBox::valueChanged,this,[this](int value){draft.pad_threshold=value;record();refresh();});
  auto* binding_row=new QHBoxLayout;
  rebind=new QPushButton("Press to bind…");rebind->setObjectName("jkpsRebindInput");
  add=new QPushButton("Add input…");add->setObjectName("jkpsAddInput");
  remove=new QPushButton("Remove input");remove->setObjectName("jkpsRemoveInput");
  binding_row->addWidget(rebind);binding_row->addWidget(add);binding_row->addWidget(remove);binding_row->addStretch();root->addLayout(binding_row);
  connect(rebind,&QPushButton::clicked,this,[this]{capture(false);});
  connect(add,&QPushButton::clicked,this,[this]{capture(true);});
  connect(remove,&QPushButton::clicked,this,[this]{
    if(selected<0||size_t(selected)>=draft.bindings.size())return;
    const auto i=selected;
    draft.bindings.erase(draft.bindings.begin()+i);draft.slots.erase(draft.slots.begin()+i);
    draft.colors.erase(draft.colors.begin()+i);draft.artwork.erase(draft.artwork.begin()+i);
    if(draft.finger_assignments)draft.fingers.erase(draft.fingers.begin()+i);
    if(draft.automatic)draft.slots=make_layout(draft.bindings.size(),draft.columns,"").slots;
    selected=std::min(i,int(draft.bindings.size())-1);record();rebuild_selector();choose(selected);
    status->setText("Input removed. Cancel to discard changes.");
  });
  auto* history_row=new QHBoxLayout;
  auto action=[&](const char* title,const char* object){
    auto* b=new QPushButton(title);b->setObjectName(object);b->setAutoDefault(false);history_row->addWidget(b);return b;
  };
  undo_button=action("Undo","jkpsLayoutUndo");redo_button=action("Redo","jkpsLayoutRedo");
  mirror_horizontal=action("Mirror left/right","jkpsMirrorHorizontal");
  mirror_vertical=action("Mirror up/down","jkpsMirrorVertical");
  history_row->addStretch();root->addLayout(history_row);
  connect(undo_button,&QPushButton::clicked,this,[this]{if(cursor>0)restore(cursor-1);});
  connect(redo_button,&QPushButton::clicked,this,[this]{if(cursor+1<history.size())restore(cursor+1);});
  connect(mirror_horizontal,&QPushButton::clicked,this,[this]{
    if(mirror_slots(draft.slots,true)){draft.automatic=false;record();refresh();}
  });
  connect(mirror_vertical,&QPushButton::clicked,this,[this]{
    if(mirror_slots(draft.slots,false)){draft.automatic=false;record();refresh();}
  });
  undo_button->setToolTip("Undo the last layout edit (Ctrl+Z outside text fields)");
  redo_button->setToolTip("Redo the last layout edit (Ctrl+Shift+Z outside text fields)");
  mirror_horizontal->setToolTip("Reflect positions within the occupied grid; preserve binding order and key widths");
  mirror_vertical->setToolTip("Reflect rows within the occupied grid");
  auto* undo_shortcut=new QShortcut(QKeySequence::Undo,this);
  auto* redo_shortcut=new QShortcut(QKeySequence::Redo,this);
  connect(undo_shortcut,&QShortcut::activated,undo_button,&QPushButton::click);
  connect(redo_shortcut,&QShortcut::activated,redo_button,&QPushButton::click);
  auto* lower=new QHBoxLayout;
  auto* automatic=new QPushButton("Automatic layout");automatic->setObjectName("jkpsAutomaticLayout");lower->addWidget(automatic);
  status=new QLabel;status->setWordWrap(true);lower->addWidget(status,1);root->addLayout(lower);
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);root->addWidget(buttons);
  connect(buttons,&QDialogButtonBox::accepted,this,&QDialog::accept);
  connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
  canvas->selection_changed=[this](int i){choose(i);};
  canvas->layout_changed=[this]{record();refresh();};
  canvas->drop_finished=[this](bool ok){status->setText(ok?"":"That position overlaps another key or is outside the grid.");};
  connect(selector,&QComboBox::currentIndexChanged,this,[this](int i){choose(i);});
  connect(span,&QSpinBox::valueChanged,this,[this](int value){
    if(selected<0)return;
    auto s=draft.slots[size_t(selected)];s.span=value;
    if(move_slot(draft.slots,size_t(selected),s)){draft.automatic=false;record();status->clear();}
    else status->setText("Not enough space to widen this key.");
    refresh();
  });
  connect(label,&QLineEdit::textEdited,this,[this](const QString& value){
    if(selected<0)return;
    auto& b=draft.bindings[size_t(selected)];b.label=value.trimmed().isEmpty()?b.name:value.toStdString();
    record(true);canvas->update();
  });
  connect(label,&QLineEdit::editingFinished,this,[this]{label_edit=false;});
  connect(color,&QPushButton::clicked,this,[this]{
    if(selected<0)return;
    auto c=QColorDialog::getColor(color_of(draft.colors[size_t(selected)].value_or(draft.accent)),this,"Key accent",QColorDialog::ShowAlphaChannel);
    if(c.isValid()){draft.colors[size_t(selected)]=color_value(c);record();refresh();}
  });
  connect(inherit,&QPushButton::clicked,this,[this]{if(selected>=0){draft.colors[size_t(selected)].reset();record();refresh();}});
  connect(automatic,&QPushButton::clicked,this,[this]{
    draft.slots=make_layout(draft.bindings.size(),draft.columns,"").slots;draft.automatic=true;record();status->clear();refresh();
  });
  if(draft.finger_only){
    // Keep the same grid and undo machinery, but never edit parent metadata.
    for(auto* widget:{static_cast<QWidget*>(span),static_cast<QWidget*>(label),static_cast<QWidget*>(color),
        static_cast<QWidget*>(inherit),static_cast<QWidget*>(artwork),static_cast<QWidget*>(device),
        static_cast<QWidget*>(threshold),static_cast<QWidget*>(rebind),static_cast<QWidget*>(add),
        static_cast<QWidget*>(remove),static_cast<QWidget*>(mirror_horizontal),
        static_cast<QWidget*>(mirror_vertical),static_cast<QWidget*>(automatic)})widget->hide();
    automatic->setEnabled(false);device_label->hide();
  }
  selected=draft.bindings.empty()?-1:0;history.push_back({draft,selected});
  choose(selected);
  if(draft.finger_only)return;
  std::unique_ptr<Display,decltype(&XCloseDisplay)> display(draft.physical_keys?nullptr:XOpenDisplay(nullptr),XCloseDisplay);
  std::vector<std::string> seen;QStringList problems;
  for(const auto& binding:draft.bindings){
    auto value=binding_identity(binding.name,display.get(),draft.physical_keys);
    if(value.empty())problems.append(QString::fromStdString(binding.name)+" (invalid or unavailable)");
    else if(std::find(seen.begin(),seen.end(),value)!=seen.end())problems.append(QString::fromStdString(binding.name)+" (duplicate)");
    else seen.push_back(std::move(value));
  }
  if(!problems.isEmpty())status->setText("Check bindings: "+problems.join(", "));

}
void LayoutEditor::rebuild_selector(){
  QSignalBlocker block(selector);selector->clear();
  for(const auto& b:draft.bindings)selector->addItem(QString::fromStdString(b.name));
  selector->setCurrentIndex(selected);
}
void LayoutEditor::capture(bool adding){
  if(draft.finger_only||(!adding&&selected<0)||(adding&&draft.bindings.size()>=32))return;
  InputCapture dialog(draft.pad_index,draft.pad_path,draft.pad_threshold,draft.physical_keys,this);
  if(dialog.exec()!=QDialog::Accepted||dialog.value.empty())return;
  std::unique_ptr<Display,decltype(&XCloseDisplay)> display(draft.physical_keys?nullptr:XOpenDisplay(nullptr),XCloseDisplay);
  const auto identity=binding_identity(dialog.value,display.get(),draft.physical_keys);
  if(identity.empty()){status->setText("The captured input could not be resolved on this system.");return;}
  for(size_t i=0;i<draft.bindings.size();++i)
    if((adding||int(i)!=selected)&&binding_identity(draft.bindings[i].name,display.get(),draft.physical_keys)==identity){
      status->setText("That input is already assigned. Choose another.");return;
    }
  if(adding){
    Slot slot{0,0,1};bool found=false;
    auto slots=draft.slots;slots.push_back(slot);
    for(int y=0;y<8&&!found;++y)for(int x=0;x<16&&!found;++x)
      if(can_place(slots,slots.size()-1,{x,y,1})){slot={x,y,1};found=true;}
    if(!found){status->setText("The grid is full.");return;}
    draft.bindings.push_back({dialog.value,dialog.value});draft.slots.push_back(slot);
    draft.colors.emplace_back();draft.artwork.emplace_back();
    if(draft.finger_assignments)draft.fingers.push_back(-1);
    selected=int(draft.bindings.size())-1;
    if(draft.automatic)draft.slots=make_layout(draft.bindings.size(),draft.columns,"").slots;
  }else draft.bindings[size_t(selected)].name=dialog.value;
  record();rebuild_selector();choose(selected);status->setText("Input assigned. Apply with OK.");
}
void LayoutEditor::record(bool merge_label){
  if(history.empty())return;
  if(draft==history[cursor].draft)return;
  history.erase(history.begin()+cursor+1,history.end());
  if(merge_label&&label_edit&&cursor>0){
    if(draft==history[cursor-1].draft){history.pop_back();--cursor;label_edit=false;}
    else history[cursor]={draft,selected};
  }else{
    history.push_back({draft,selected});++cursor;
    if(history.size()>41){history.erase(history.begin());--cursor;}
    label_edit=merge_label;
  }
  undo_button->setEnabled(cursor>0);redo_button->setEnabled(cursor+1<history.size());
}
void LayoutEditor::restore(size_t index){
  if(index>=history.size())return;
  cursor=index;label_edit=false;
  draft=history[cursor].draft;selected=history[cursor].selected;
  rebuild_selector();canvas->select(selected);status->clear();refresh();
}
void LayoutEditor::choose(int i){
  label_edit=false;selected=i;
  if(!history.empty())history[cursor].selected=i;
  canvas->select(i);refresh();
}
void LayoutEditor::refresh(){
  QSignalBlocker b1(selector),b2(span),b3(label),b4(device),b5(threshold);
  device->setCurrentIndex(draft.pad_path.empty()?device->findData(draft.pad_index):device->findData(QString::fromStdString(draft.pad_path)));threshold->setValue(draft.pad_threshold);
  undo_button->setEnabled(cursor>0);redo_button->setEnabled(cursor+1<history.size());
  mirror_horizontal->setEnabled(!draft.finger_only&&!draft.slots.empty());mirror_vertical->setEnabled(!draft.finger_only&&!draft.slots.empty());
  selector->setCurrentIndex(selected);
  bool valid=selected>=0 && size_t(selected)<draft.slots.size();
  const bool editable=valid&&!draft.finger_only;
  span->setEnabled(editable);label->setEnabled(editable);color->setEnabled(editable);inherit->setEnabled(editable);artwork->setEnabled(editable);rebind->setEnabled(editable);remove->setEnabled(editable);add->setEnabled(!draft.finger_only&&draft.bindings.size()<32);
  device->setEnabled(!draft.finger_only);threshold->setEnabled(!draft.finger_only);
  if(finger){QSignalBlocker block(finger);finger->setEnabled(valid);
    finger->setCurrentIndex(valid?finger->findData(draft.fingers[size_t(selected)]):-1);}

  if(valid){
    span->setValue(draft.slots[size_t(selected)].span);
    label->setText(QString::fromStdString(draft.bindings[size_t(selected)].label));
    artwork->setText(draft.artwork[size_t(selected)].empty()?"SVG artwork…":"SVG artwork… (assigned)");
    auto c=color_of(draft.colors[size_t(selected)].value_or(draft.accent));
    QPixmap swatch(16,16);swatch.fill(c);color->setIcon(QIcon(swatch));
  }
  canvas->update();
}
bool edit_source_layout(obs_source* source){
  auto* app=qobject_cast<QApplication*>(QCoreApplication::instance());
  if(!source || !app || QThread::currentThread()!=app->thread())return false;
  std::unique_ptr<obs_source_t,decltype(&obs_source_release)> hold(obs_source_get_ref(source),obs_source_release);
  if(!hold)return false;
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> settings(obs_source_get_settings(hold.get()),obs_data_release);
  if(!settings)return false;
  auto* own=settings.get();
  const bool companion=std::string(obs_source_get_id(hold.get()))=="jkps.companion";
  const std::string original_link=companion?obs_data_get_string(own,"companion_link"):"";
  const std::string original_fingers=companion?obs_data_get_string(own,"companion_finger_map"):"";
  std::unique_ptr<obs_source_t,decltype(&obs_source_release)> parent(nullptr,obs_source_release);
  std::unique_ptr<obs_data_t,decltype(&obs_data_release)> parent_settings(nullptr,obs_data_release);
  if(!original_link.empty()){
    parent.reset(obs_get_source_by_uuid(original_link.c_str()));
    if(!parent||obs_source_removed(parent.get())||std::string(obs_source_get_id(parent.get()))!="jkps.key-overlay")return false;
    parent_settings.reset(obs_source_get_settings(parent.get()));
    if(!parent_settings)return false;
  }
  auto* d=parent_settings?parent_settings.get():own;
  LayoutDraft draft;
  draft.finger_assignments=companion;draft.finger_only=bool(parent);
  if(companion)draft.fingers=parse_finger_map(original_fingers);
  const std::string original_keys=obs_data_get_string(d,"keys"),original_positions=obs_data_get_string(d,"positions"),original_colors=obs_data_get_string(d,"key_colors");
  const auto original_columns=obs_data_get_int(d,"columns");
  const auto original_pad=obs_data_get_int(d,"pad_index"),original_threshold=obs_data_get_int(d,"pad_threshold");
  const std::string original_backend=obs_data_get_string(d,"input_backend");
  draft.physical_keys=original_backend=="evdev"||obs_get_nix_platform()==OBS_NIX_PLATFORM_WAYLAND;
  draft.bindings=parse_bindings(original_keys);
  draft.pad_path=obs_data_get_string(d,"pad_path");draft.pad_index=int(obs_data_get_int(d,"pad_index"));draft.pad_threshold=int(obs_data_get_int(d,"pad_threshold"));
  draft.columns=static_cast<int>(std::clamp(obs_data_get_int(d,"columns"),1LL,16LL));
  auto layout=make_layout(draft.bindings.size(),draft.columns,original_positions);
  draft.slots=std::move(layout.slots);draft.automatic=!layout.custom;
  draft.colors=parse_colors(original_colors);draft.accent=uint32_t(obs_data_get_int(d,"active"));
  draft.artwork=read_svg_settings(d,draft.bindings);
  draft.colors.resize(draft.bindings.size());
  if(companion)draft.fingers.resize(draft.bindings.size(),-1);
  const auto initial=draft;
  LayoutEditor editor(std::move(draft));
  if(auto* active=QApplication::activeWindow()){
    auto area=active->screen()->availableGeometry();
    editor.resize(std::min(editor.width(),area.width()-20),std::min(editor.height(),area.height()-20));
    editor.move(area.center()-editor.rect().center());
  }
  if(editor.exec()!=QDialog::Accepted)return false;
  if(obs_source_removed(hold.get())||(parent&&obs_source_removed(parent.get())))return false;
  if(companion&&(original_link!=obs_data_get_string(own,"companion_link")||
                 original_fingers!=obs_data_get_string(own,"companion_finger_map")))return false;
  // Do not overwrite a concurrent external edit while the modal dialog was open.
  if(original_keys!=obs_data_get_string(d,"keys") || original_positions!=obs_data_get_string(d,"positions") || original_colors!=obs_data_get_string(d,"key_colors") || original_columns!=obs_data_get_int(d,"columns"))return false;
  if(original_backend!=obs_data_get_string(d,"input_backend") || read_svg_settings(d,initial.bindings)!=initial.artwork || initial.pad_path!=obs_data_get_string(d,"pad_path") || original_pad!=obs_data_get_int(d,"pad_index") || original_threshold!=obs_data_get_int(d,"pad_threshold"))return false;
  const auto& result=editor.result();
  bool labels_changed=result.bindings.size()!=initial.bindings.size();
  bool identities_changed=labels_changed;
  for(size_t i=0;i<std::min(result.bindings.size(),initial.bindings.size());++i){
    if(result.bindings[i].label!=initial.bindings[i].label)labels_changed=true;
    if(result.bindings[i].name!=initial.bindings[i].name)identities_changed=true;
  }
  labels_changed|=identities_changed;
  const bool positions_changed=result.automatic!=initial.automatic || serialize_slots(result.slots)!=serialize_slots(initial.slots);
  const bool colors_changed=result.colors!=initial.colors;
  const bool artwork_changed=identities_changed||result.artwork!=initial.artwork;
  const bool device_changed=result.pad_path!=initial.pad_path||result.pad_index!=initial.pad_index||result.pad_threshold!=initial.pad_threshold;
  const bool fingers_changed=companion&&result.fingers!=initial.fingers;
  if(parent){
    if(!fingers_changed)return false;
    obs_data_set_string(own,"companion_finger_map",serialize_fingers(result.fingers).c_str());
    obs_source_update(hold.get(),nullptr);return true;
  }
  if(!labels_changed && !positions_changed && !colors_changed && !artwork_changed && !device_changed&&!fingers_changed)return false;
  std::string keys,colors;
  for(size_t i=0;i<result.bindings.size();++i){
    if(i){keys+=',';colors+=',';}
    auto& b=result.bindings[i];keys+=b.name+":"+b.label;
    if(result.colors[i]){
      auto c=*result.colors[i];char buf[10];std::snprintf(buf,sizeof buf,"#%02x%02x%02x%02x",c&255,(c>>8)&255,(c>>16)&255,c>>24);colors+=buf;
    }
  }
  if(labels_changed)obs_data_set_string(d,"keys",keys.c_str());
  if(positions_changed)obs_data_set_string(d,"positions",result.automatic?"":serialize_slots(result.slots).c_str());
  if(colors_changed)obs_data_set_string(d,"key_colors",colors.c_str());
  if(artwork_changed)write_svg_settings(d,result.bindings,result.artwork);
  if(fingers_changed)obs_data_set_string(own,"companion_finger_map",serialize_fingers(result.fingers).c_str());
  if(device_changed){obs_data_set_string(d,"pad_path",result.pad_path.c_str());obs_data_set_int(d,"pad_index",result.pad_index);obs_data_set_int(d,"pad_threshold",result.pad_threshold);}
  obs_source_update(hold.get(),nullptr);
  return true;
}
}
