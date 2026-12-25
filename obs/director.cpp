#include "director.hpp"
#include "rhythm_setup.hpp"
#include "director_actions.hpp"
#include "tosu.hpp"
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QApplication>
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>
#include <QElapsedTimer>
#include <QStringList>
#include <QVBoxLayout>
#include <chrono>
#include <array>
#include <cstring>

namespace jkps {
namespace {
constexpr auto config_key="jkps_scene_director_v1";
constexpr auto modes=std::array{"Any mode","Standard","Taiko","Catch","Mania","Groove Coaster","Music Diver"};
struct Config{
  bool enabled=false,protect=true,observe_only=false;
  int delay=250,port=24050;
  TelemetryProvider provider=TelemetryProvider::Tosu;
  std::vector<DirectorRule> rules;
};
QString q(const std::string& s){return QString::fromStdString(s);}
std::string id(QComboBox* box){return box->currentData().toString().toStdString();}
void pick(QComboBox* box,const std::string& value){
  int row=box->findData(q(value));
  if(row<0&&!value.empty()){box->addItem("Missing / unavailable",q(value));row=box->count()-1;}
  box->setCurrentIndex(std::max(0,row));
}
struct FrontendList{
  obs_frontend_source_list list{};
  bool transitions;
  explicit FrontendList(bool tr):transitions(tr){if(tr)obs_frontend_get_transitions(&list);else obs_frontend_get_scenes(&list);}
  std::string identity(obs_source_t* source)const{
    // Built-in transitions are recreated with fresh UUIDs on every OBS start.
    // OBS itself persists transition overrides by name; also require type to
    // avoid matching a replacement with a different implementation.
    if(transitions){
      const char* type=obs_source_get_id(source);const char* name=obs_source_get_name(source);
      return type&&name?std::string("transition:")+type+":"+name:std::string{};
    }
    return source_uuid(source);
  }
  ~FrontendList(){obs_frontend_source_list_free(&list);}
  SourceRef find(const std::string& uuid)const{
    for(size_t i=0;i<list.sources.num;++i){auto* s=list.sources.array[i];if((identity(s)==uuid||(transitions&&source_uuid(s)==uuid))&&!obs_source_removed(s))return SourceRef(obs_source_get_ref(s));}
    return {};
  }
  void fill(QComboBox* box,const QString& empty)const{
    box->addItem(empty,QString());
    for(size_t i=0;i<list.sources.num;++i){
      auto* s=list.sources.array[i];auto uuid=identity(s);
      if(!uuid.empty())box->addItem(QString::fromUtf8(obs_source_get_name(s)),q(uuid));
    }
  }
};
QByteArray encode(const Config& cfg){
  QJsonArray rules;
  for(auto& r:cfg.rules){
    QJsonArray actions;
    for(auto& a:r.visibility)actions.append(QJsonObject{{"item",QString::number(a.item)},{"source",q(a.source)},{"visible",a.visible}});
    rules.append(QJsonObject{{"state",int(r.activity)},{"mode",r.mode},{"scene",q(r.scene)},{"switch",r.switch_scene},
      {"transition",q(r.transition)},{"duration",r.duration},{"visibility",actions}});
  }
  return QJsonDocument(QJsonObject{{"version",1},{"enabled",cfg.enabled},{"observeOnly",cfg.observe_only},{"protect",cfg.protect},{"delay",cfg.delay},
    {"provider",telemetry_provider_key(cfg.provider)},{"port",cfg.port},{"rules",rules}}).toJson(QJsonDocument::Compact);
}
Config decode(const char* raw){
  Config c; if(!raw||strlen(raw)>262144)return c;
  auto j=QJsonDocument::fromJson(QByteArray(raw)).object();
  if(j.value("version").toInt()!=1)return c;
  c.enabled=j.value("enabled").toBool(false);c.observe_only=j.value("observeOnly").toBool(false);c.protect=j.value("protect").toBool(true);
  c.delay=std::clamp(j.value("delay").toInt(250),0,5000);
  c.provider=telemetry_provider(j.value("provider").toString().toStdString());
  c.port=std::clamp(j.value("port").toInt(c.provider==TelemetryProvider::Tosu?24050:20727),1,65535);
  auto rules=j.value("rules").toArray();
  if(rules.size()>64){c.enabled=false;return c;}
  for(auto value:rules){
    auto v=value.toObject();int state=v.value("state").toInt(0),mode=v.value("mode").toInt(-1);
    if(state<1||state>int(Activity::multiplayer)||mode< -1||mode>5){c.enabled=false;continue;}
    DirectorRule r; r.activity=Activity(state);r.mode=mode;r.scene=v.value("scene").toString().toStdString();
    r.switch_scene=v.value("switch").toBool(true);r.transition=v.value("transition").toString().toStdString();
    r.duration=std::clamp(v.value("duration").toInt(300),50,20000);
    auto actions=v.value("visibility").toArray();
    if(r.scene.empty()||r.scene.size()>128||r.transition.size()>512||actions.size()>64){c.enabled=false;continue;}
    for(auto item:actions){
      auto a=item.toObject();bool ok=false;auto number=a.value("item").toString().toLongLong(&ok);
      auto src=a.value("source").toString().toStdString();
      if(!ok||number<=0||src.empty()||src.size()>128||!a.value("visible").isBool()){c.enabled=false;continue;}
      r.visibility.push_back({number,a.value("visible").toBool(),src});
    }
    if(std::any_of(c.rules.begin(),c.rules.end(),[&](auto& other){return other.activity==r.activity&&other.mode==r.mode;})){c.enabled=false;continue;}
    c.rules.push_back(std::move(r));
  }
  return c;
}
// Non-mutating preflight shared by execution and dry-run preview.
QString rule_error(const DirectorRule& r,const std::string& current,SourceRef& target,SourceRef& transition,std::vector<ItemRef>& items){
  FrontendList scenes(false);target=scenes.find(r.scene);
  if(!target)return "Target scene missing";
  if(!r.switch_scene&&current!=r.scene)return "Target is not the program scene";
  if(r.switch_scene&&!r.transition.empty()){
    FrontendList transitions(true);transition=transitions.find(r.transition);
    if(!transition)return "Transition missing";
  }
  if(!resolve_visibility(obs_scene_from_source(target.get()),r.visibility,items))return "Scene item missing or replaced";
  return {};
}
bool quick_setup(QWidget* parent,std::vector<DirectorRule>& rules,TelemetryProvider provider){
  QDialog dlg(parent);dlg.setWindowTitle("Quick scene setup");dlg.resize(440,270);
  auto* root=new QVBoxLayout(&dlg);auto* hint=new QLabel("Choose existing scenes. This only adds missing Any-mode rules to the draft. Review and Save before any automation can run.");
  hint->setWordWrap(true);root->addWidget(hint);
  auto* form=new QFormLayout;root->addLayout(form);FrontendList scenes(false);
  std::vector<std::pair<Activity,QComboBox*>> rows;
  for(auto state:{Activity::menu,Activity::selection,Activity::playing,Activity::results,Activity::watching}){
    if(provider==TelemetryProvider::AppBridge&&state!=Activity::playing&&state!=Activity::watching)continue;
    if(provider!=TelemetryProvider::AppBridge&&state==Activity::watching)continue;
    if(provider==TelemetryProvider::StreamCompanion&&state==Activity::selection)continue;
    auto* box=new QComboBox;scenes.fill(box,"Leave unchanged");
    for(const auto& rule:rules)if(rule.activity==state&&rule.mode==-1){
      pick(box,rule.scene);box->setEnabled(false);box->setToolTip("An existing rule is preserved.");break;
    }
    form->addRow(activity_name(state),box);rows.emplace_back(state,box);
  }
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);root->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  if(dlg.exec()!=QDialog::Accepted)return false;
  bool changed=false;
  for(const auto& [state,box]:rows)if(box->isEnabled()&&scenes.find(id(box)))changed|=append_scene_rule(rules,state,-1,id(box));
  return changed;
}
bool edit_rule(QWidget* parent,DirectorRule& r){
  QDialog dlg(parent);dlg.setWindowTitle("Rhythm scene rule");dlg.resize(520,520);
  auto* root=new QVBoxLayout(&dlg);auto* form=new QFormLayout;root->addLayout(form);
  auto* state=new QComboBox;for(int i=1;i<=int(Activity::multiplayer);++i)state->addItem(activity_name(Activity(i)),i);
  state->setCurrentIndex(std::max(0,int(r.activity)-1));form->addRow("Game state",state);
  auto* mode=new QComboBox;for(int i=0;i<int(modes.size());++i)mode->addItem(modes[i],i-1);
  mode->setCurrentIndex(std::clamp(r.mode+1,0,int(modes.size())-1));form->addRow("Ruleset",mode);
  FrontendList scenes(false),transitions(true);
  auto* scene=new QComboBox;scenes.fill(scene,"Choose a scene");pick(scene,r.scene);form->addRow("Target scene",scene);
  auto* sw=new QCheckBox("Switch program scene");sw->setChecked(r.switch_scene);form->addRow(sw);
  auto* transition=new QComboBox;transitions.fill(transition,"Use normal OBS transition");pick(transition,r.transition);form->addRow("Transition",transition);
  auto* duration=new QSpinBox;duration->setRange(50,20000);duration->setSuffix(" ms");duration->setValue(r.duration);form->addRow("Transition duration",duration);
  auto* note=new QLabel("Visibility actions apply only to the selected scene's top-level sources and groups. If switching is off, actions run only when that scene is already on program.");note->setWordWrap(true);root->addWidget(note);
  auto* items=new QTableWidget(0,2);items->setHorizontalHeaderLabels({"Scene item","Action"});items->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);items->setSelectionBehavior(QAbstractItemView::SelectRows);root->addWidget(items);
  auto fill_items=[&](const std::vector<VisibilityAction>& saved){
    items->setRowCount(0);auto src=scenes.find(id(scene));auto* target=src?obs_scene_from_source(src.get()):nullptr;if(!target)return;
    struct Payload{QTableWidget* table;const std::vector<VisibilityAction>& saved;};
    Payload payload{items,saved};
    obs_scene_enum_items(target,[](obs_scene_t*,obs_sceneitem_t* item,void* ptr){
      auto& p=*static_cast<Payload*>(ptr);auto* s=obs_sceneitem_get_source(item);
      int row=p.table->rowCount();p.table->insertRow(row);
      auto* name=new QTableWidgetItem(QString::fromUtf8(obs_source_get_name(s)));
      name->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
      auto n=obs_sceneitem_get_id(item);auto uuid=source_uuid(s);
      name->setData(Qt::UserRole,QVariant::fromValue<qlonglong>(n));name->setData(Qt::UserRole+1,q(uuid));
      p.table->setItem(row,0,name);auto* action=new QComboBox;
      action->addItems({"Keep unchanged","Show","Hide"});
      for(auto& a:p.saved)if(a.item==n&&a.source==uuid)action->setCurrentIndex(a.visible?1:2);
      p.table->setCellWidget(row,1,action);return true;
    },&payload);
  };
  fill_items(r.visibility);
  if(auto target=scenes.find(r.scene);target){
    std::vector<ItemRef> resolved;
    if(!resolve_visibility(obs_scene_from_source(target.get()),r.visibility,resolved))
      note->setText(note->text()+"\nSome previously configured items are missing; review the replacement actions before saving.");
  }
  QObject::connect(scene,&QComboBox::currentIndexChanged,&dlg,[&]{fill_items({});});
  auto update_transition=[&]{transition->setEnabled(sw->isChecked());duration->setEnabled(sw->isChecked()&&transition->currentIndex()>0);};
  QObject::connect(sw,&QCheckBox::toggled,&dlg,update_transition);
  QObject::connect(transition,&QComboBox::currentIndexChanged,&dlg,update_transition);update_transition();
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);root->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,[&]{
    auto target=scenes.find(id(scene));if(!target){QMessageBox::warning(&dlg,"Rule","Choose an existing scene.");return;}
    if(sw->isChecked()&&!id(transition).empty()&&!transitions.find(id(transition))){QMessageBox::warning(&dlg,"Rule","Choose an existing transition.");return;}
    std::vector<VisibilityAction> actions;
    for(int row=0;row<items->rowCount();++row){
      auto* action=qobject_cast<QComboBox*>(items->cellWidget(row,1));auto* name=items->item(row,0);
      if(action&&action->currentIndex()>0)actions.push_back({name->data(Qt::UserRole).toLongLong(),action->currentIndex()==1,name->data(Qt::UserRole+1).toString().toStdString()});
    }
    if(!sw->isChecked()&&actions.empty()){QMessageBox::warning(&dlg,"Rule","Select at least one visibility action.");return;}
    if(actions.size()>64){QMessageBox::warning(&dlg,"Rule","Use at most 64 actions per rule.");return;}
    r.activity=Activity(state->currentData().toInt());r.mode=mode->currentData().toInt();r.scene=id(scene);
    r.switch_scene=sw->isChecked();r.transition=r.switch_scene?id(transition):"";r.duration=duration->value();r.visibility=std::move(actions);dlg.accept();
  });
  return dlg.exec()==QDialog::Accepted;
}

class Director{
  Config cfg;
  TosuPoller poller;
  DirectorPolicy policy;
  StableObservation observations;
  QTimer timer;
  QPointer<QAction> menu,setup_menu;
  QPointer<QDialog> dialog,setup_dialog;
  QString status="Disabled";
  bool ready=false,editing=false,retired=false,setup_running=false;
  uint64_t collection_generation=0;
  std::optional<GameContext> published;
  bool connected=false;
  static int64_t now(){return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
  void stop_polling(){timer.stop();poller.configure(false,cfg.port,cfg.provider);policy.reset();observations.reset();if(connected)publish({},false);published.reset();connected=false;}
  void start_polling(){
    stop_polling();
    if(ready&&(cfg.enabled||cfg.observe_only)&&!retired){try{poller.configure(true,cfg.port,cfg.provider);timer.start(100);status="Waiting for telemetry";}catch(...){cfg.enabled=false;status="Unable to start telemetry worker";}}
    else status="Disabled";
  }
  void report(QString message){
    if(status==message)return;
    status=std::move(message);
    blog(LOG_INFO,"[JKPS Director] %s",status.toUtf8().constData());
  }
  void apply(const DirectorRule& r,const std::string& current){
    SourceRef target,transition;
    std::vector<ItemRef> items;
    const auto error=rule_error(r,current,target,transition,items);
    if(!error.isEmpty()){report("Rule skipped: "+error);return;}
    // Validate every action before touching any visibility or transition.
    apply_visibility(items,r.visibility);
    if(r.switch_scene&&current!=r.scene){
      policy.expect_scene(r.scene);
      ScopedSceneTransition scoped(target.get(),transition.get(),r.duration);
      obs_frontend_set_current_scene(target.get());
      SourceRef actual(obs_frontend_get_current_scene());
      if(source_uuid(actual.get())!=r.scene){policy.cancel_expected();report("Scene switch not confirmed");return;}
    }
    report(QString("Applied: %1").arg(QString::fromUtf8(obs_source_get_name(target.get()))));
  }
  void publish(GameContext c,bool live){
    if(published&&*published==c&&connected==live)return;
    published=c;connected=live;
    calldata_t data;calldata_init(&data);
    calldata_set_int(&data,"state",int(c.activity));calldata_set_int(&data,"mode",c.mode);
    calldata_set_bool(&data,"connected",live);
    signal_handler_signal(obs_get_signal_handler(),"jkps_game_state_changed",&data);
    calldata_free(&data);
  }
  void tick(){
    if(!ready||retired||editing||(!cfg.enabled&&!cfg.observe_only))return;
    SourceRef current(obs_frontend_get_current_scene());auto uuid=source_uuid(current.get());
    if(uuid.empty())return;
    auto snapshot=poller.shared_snapshot();
    GameContext context=snapshot?snapshot->context:GameContext{};
    const bool live=bool(snapshot)&&context.activity!=Activity::unknown;
    const auto stamp=now();
    if(auto event=observations.observe(context,stamp,cfg.delay))publish(*event,event->activity!=Activity::unknown);
    if(!cfg.enabled){report(live?"Monitoring game-state events":"Telemetry unavailable");return;}
    // Studio Mode intentionally suspends program automation. No preview hijacking.
    if(obs_frontend_preview_program_mode_active()){
      policy.observe({},uuid,now(),cfg.delay,cfg.protect);report("Suspended in Studio Mode");return;
    }
    if(!live){
      policy.observe({},uuid,now(),cfg.delay,cfg.protect);report("Telemetry unavailable; keeping current scene");return;
    }
    auto next=policy.observe(context,uuid,now(),cfg.delay,cfg.protect);
    if(policy.overridden())report("Manual override; waiting for next game state");
    else if(next){
      if(auto* rule=select_rule(cfg.rules,*next)){auto copy=*rule;apply(copy,uuid);}
      else report(QString("No rule: %1").arg(activity_name(next->activity)));
    }

  }
  void open_setup(){
    if(retired||!ready)return;
    if(setup_dialog){setup_dialog->raise();setup_dialog->activateWindow();return;}
    if(dialog){dialog->raise();dialog->activateWindow();return;}
    if(setup_running)return;
    const auto generation=collection_generation;
    auto* window=qobject_cast<QMainWindow*>(static_cast<QWidget*>(obs_frontend_get_main_window()));
    if(!window)return;
    setup_running=true;
    // Never nest owner dialogs inside the hub. Reopen the hub with fresh
    // status and menu discovery after the owner completes its own edit.
    while(ready&&!retired&&generation==collection_generation){
      auto endpoint=cfg.provider==TelemetryProvider::AppBridge?QString("Local Unix socket"):QString("localhost:%1").arg(cfg.port);
      auto description=QString("%1 · %2\n%3").arg(telemetry_provider_name(cfg.provider),endpoint,status);
      auto action=choose_rhythm_setup(window,menu,description,cfg.observe_only,cfg.enabled,setup_dialog);
      if(!action||!action->isEnabled()||!ready||retired||generation!=collection_generation)break;
      action->trigger();
    }
    setup_running=false;
  }
  void open(){
    if(retired||!ready)return;
    if(dialog){dialog->raise();dialog->activateWindow();return;}
    auto* parent=static_cast<QWidget*>(obs_frontend_get_main_window());
    QDialog dlg(parent);dialog=&dlg;editing=true;
    dlg.setWindowTitle("Rhythm Scene Director");dlg.resize(690,480);
    Config draft=cfg;const auto generation=collection_generation;
    auto* root=new QVBoxLayout(&dlg);auto* form=new QFormLayout;root->addLayout(form);
    auto* enabled=new QCheckBox("Enable automatic scene and source actions");enabled->setChecked(draft.enabled);form->addRow(enabled);
    auto* monitor=new QCheckBox("Monitor game-state events for other plugins (without scene switching)");monitor->setChecked(draft.observe_only);form->addRow(monitor);
    auto* provider=new QComboBox;provider->addItems({"tosu","StreamCompanion","AppBridge (custom rulesets)"});provider->setCurrentIndex(int(draft.provider));form->addRow("Telemetry provider",provider);
    auto* port=new QSpinBox;port->setRange(1,65535);port->setValue(draft.port);form->addRow("Localhost port",port);port->setEnabled(draft.provider!=TelemetryProvider::AppBridge);
    QObject::connect(provider,&QComboBox::currentIndexChanged,&dlg,[&](int n){port->setEnabled(n!=2);if(n!=2)port->setValue(n?20727:24050);});
    auto* delay=new QSpinBox;delay->setRange(0,5000);delay->setSuffix(" ms");delay->setValue(draft.delay);form->addRow("Stable state delay",delay);
    auto* protect=new QCheckBox("Respect manual scene changes until the next game state");protect->setChecked(draft.protect);form->addRow(protect);
    auto* label=new QLabel("Last status: "+status);label->setWordWrap(true);root->addWidget(label);
    auto* probe_row=new QHBoxLayout;
    auto* probe=new QPushButton("Test connection");probe->setObjectName("jkpsTestConnection");
    auto* detect=new QPushButton("Detect providers");detect->setObjectName("jkpsDetectProviders");
    probe_row->addWidget(probe);probe_row->addWidget(detect);probe_row->addStretch();root->addLayout(probe_row);
    auto* probe_status=new QLabel("Test localhost telemetry before enabling automation.");probe_status->setWordWrap(true);root->addWidget(probe_status);
    TosuPoller tosu_probe,sc_probe,native_probe;QTimer probe_timer;QElapsedTimer probe_clock;
    bool try_tosu=false,try_sc=false,try_native=false,detecting=false;int tested_port=24050;
    auto stop_probe=[&]{
      probe_timer.stop();tosu_probe.configure(false,24050);sc_probe.configure(false,20727,TelemetryProvider::StreamCompanion);native_probe.configure(false,0,TelemetryProvider::AppBridge);
      probe->setEnabled(true);detect->setEnabled(true);provider->setEnabled(true);port->setEnabled(provider->currentIndex()!=2);
    };
    auto describe=[](const std::optional<TosuSnapshot>& snapshot){
      if(!snapshot)return QString("No usable response");
      auto c=snapshot->context;
      return QString("%1 · %2").arg(activity_name(c.activity),c.mode>=0&&c.mode<=5?modes[c.mode+1]:"Unknown mode");
    };
    QObject::connect(&probe_timer,&QTimer::timeout,&dlg,[&]{
      const auto a=try_tosu?tosu_probe.snapshot():std::optional<TosuSnapshot>{};
      const auto b=try_sc?sc_probe.snapshot():std::optional<TosuSnapshot>{};
      const auto n=try_native?native_probe.snapshot():std::optional<TosuSnapshot>{};
      const bool done=probe_clock.elapsed()>=3500||((!try_tosu||a)&&(!try_sc||b)&&(!try_native||n));
      QStringList messages;
      if(try_tosu)messages<<"tosu: "+(a?describe(a):done?"No usable response":"Checking…");
      if(try_sc)messages<<"StreamCompanion: "+(b?describe(b):done?"No usable response":"Checking…");
      if(try_native)messages<<"AppBridge: "+(n?describe(n):done?"No usable response (check sender and socket owner)":"Checking…");
      probe_status->setText(messages.join(" | "));
      if(done){
        // Only select a provider when exactly one standard endpoint replied.
        if(detecting&&(int(bool(a))+int(bool(b))+int(bool(n))==1)){
          provider->setCurrentIndex(n?2:b?1:0);if(!n)port->setValue(b?20727:24050);
          probe_status->setText(probe_status->text()+" · Selected for review");
        }
        stop_probe();
      }
    });
    auto begin_probe=[&](bool both){
      stop_probe();detecting=both;tested_port=port->value();
      try_tosu=both||provider->currentIndex()==0;try_sc=both||provider->currentIndex()==1;try_native=both||provider->currentIndex()==2;
      probe->setEnabled(false);detect->setEnabled(false);provider->setEnabled(false);port->setEnabled(false);
      probe_status->setText("Checking local provider(s)… No automation will run.");
      try{
        if(try_tosu)tosu_probe.configure(true,both?24050:tested_port,TelemetryProvider::Tosu,false);
        if(try_sc)sc_probe.configure(true,both?20727:tested_port,TelemetryProvider::StreamCompanion,false);
        if(try_native)native_probe.configure(true,0,TelemetryProvider::AppBridge,false);
        probe_clock.start();probe_timer.start(100);
      }catch(...){stop_probe();probe_status->setText("Unable to start connection test");}
    };
    QObject::connect(probe,&QPushButton::clicked,&dlg,[&]{begin_probe(false);});
    QObject::connect(detect,&QPushButton::clicked,&dlg,[&]{begin_probe(true);});
    auto* list=new QListWidget;root->addWidget(list);
    auto refresh=[&]{
      int row=list->currentRow();list->clear();FrontendList scenes(false);
      for(auto& r:draft.rules){
        auto target=scenes.find(r.scene);
        QString name=target?QString::fromUtf8(obs_source_get_name(target.get())):"Missing scene";
        list->addItem(QString("%1 · %2 → %3%4 (%5 visibility actions)").arg(activity_name(r.activity),modes[r.mode+1],name,r.switch_scene?"":" [visibility only]").arg(r.visibility.size()));
      }
      if(list->count())list->setCurrentRow(std::clamp(row,0,list->count()-1));
    };refresh();
    auto* tools=new QHBoxLayout;root->addLayout(tools);
    auto* add=new QPushButton("Add rule");auto* edit=new QPushButton("Edit");auto* remove=new QPushButton("Remove");tools->addWidget(add);tools->addWidget(edit);tools->addWidget(remove);tools->addStretch();
    auto* quick=new QPushButton("Quick setup…");tools->insertWidget(0,quick);
    auto* dry=new QPushButton("Dry run…");tools->insertWidget(1,dry);
    QObject::connect(quick,&QPushButton::clicked,&dlg,[&]{
      if(quick_setup(&dlg,draft.rules,TelemetryProvider(provider->currentIndex())))refresh();
    });
    QObject::connect(dry,&QPushButton::clicked,&dlg,[&]{
      const int row=list->currentRow();if(row<0||row>=int(draft.rules.size()))return;
      SourceRef target,transition,current(obs_frontend_get_current_scene());std::vector<ItemRef> items;
      auto& rule=draft.rules[size_t(row)];const auto error=rule_error(rule,source_uuid(current.get()),target,transition,items);
      if(!error.isEmpty()){QMessageBox::information(&dlg,"Dry run","Would skip: "+error+"\nNo changes made.");return;}
      const auto name=QString::fromUtf8(obs_source_get_name(target.get()));
      const QString description=(rule.switch_scene?"Switch to ":"Keep current scene: ")+name+
        QString("\n%1 visibility action(s)\nTransition: %2").arg(items.size()).arg(transition?QString::fromUtf8(obs_source_get_name(transition.get())):QString("Normal OBS transition"));
      QMessageBox::information(&dlg,"Dry run",description+"\nNo changes made.");
    });
    auto unique=[&](const DirectorRule& r,int except){
      for(size_t i=0;i<draft.rules.size();++i)if(int(i)!=except&&draft.rules[i].activity==r.activity&&draft.rules[i].mode==r.mode)return false;
      return true;
    };
    QObject::connect(add,&QPushButton::clicked,&dlg,[&]{
      if(draft.rules.size()>=64)return;
      DirectorRule r;if(edit_rule(&dlg,r)){
        if(!unique(r,-1)){QMessageBox::warning(&dlg,"Duplicate rule","Edit the existing state and mode rule.");return;}
        draft.rules.push_back(std::move(r));refresh();list->setCurrentRow(list->count()-1);
      }
    });
    auto edit_selected=[&]{
      int row=list->currentRow();if(row<0||row>=int(draft.rules.size()))return;
      auto r=draft.rules[size_t(row)];if(edit_rule(&dlg,r)){
        if(!unique(r,row)){QMessageBox::warning(&dlg,"Duplicate rule","This state and mode already has a rule.");return;}
        draft.rules[size_t(row)]=std::move(r);refresh();
      }
    };
    QObject::connect(edit,&QPushButton::clicked,&dlg,edit_selected);
    QObject::connect(list,&QListWidget::itemDoubleClicked,&dlg,[&](QListWidgetItem*){edit_selected();});
    QObject::connect(remove,&QPushButton::clicked,&dlg,[&]{int row=list->currentRow();if(row>=0&&row<int(draft.rules.size())){draft.rules.erase(draft.rules.begin()+row);refresh();}});
    auto* hint=new QLabel("Mode-specific rules take precedence over Any mode. Unknown/disconnected telemetry never switches scenes. Automatic switching pauses in Studio Mode and while this editor is open.");hint->setWordWrap(true);root->addWidget(hint);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);root->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
    const auto accepted=dlg.exec()==QDialog::Accepted;stop_probe();
    if(accepted&&ready&&!retired&&generation==collection_generation){
      draft.enabled=enabled->isChecked();draft.observe_only=monitor->isChecked();draft.provider=TelemetryProvider(provider->currentIndex());
      draft.port=port->value();draft.delay=delay->value();draft.protect=protect->isChecked();
      cfg=std::move(draft);start_polling();obs_frontend_save();
    }
    editing=false;dialog.clear();
  }
  static void save_cb(obs_data_t* data,bool saving,void* ptr){
    auto& self=*static_cast<Director*>(ptr);
    if(saving)obs_data_set_string(data,config_key,encode(self.cfg).constData());
    else{self.stop_polling();self.cfg=decode(obs_data_get_string(data,config_key));if(self.ready)self.start_polling();}
  }
  static void event_cb(obs_frontend_event event,void* ptr){
    auto& self=*static_cast<Director*>(ptr);
    switch(event){
      case OBS_FRONTEND_EVENT_FINISHED_LOADING:case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
        self.ready=true;self.start_polling();break;
      case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
        self.ready=false;++self.collection_generation;self.stop_polling();
        if(self.setup_dialog)self.setup_dialog->reject();
        if(self.dialog){
          if(auto* child=qobject_cast<QDialog*>(QApplication::activeModalWidget());child&&self.dialog->isAncestorOf(child))child->reject();
          self.dialog->reject();
        }break;
      case OBS_FRONTEND_EVENT_EXIT:case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
        self.ready=false;++self.collection_generation;self.stop_polling();
        if(self.setup_dialog)self.setup_dialog->reject();
        if(self.dialog){
          if(auto* child=qobject_cast<QDialog*>(QApplication::activeModalWidget());child&&self.dialog->isAncestorOf(child))child->reject();
          self.dialog->reject();
        }break;
      default:break;
    }
  }
public:
  Director(){
    QObject::connect(&timer,&QTimer::timeout,&timer,[this]{tick();});
    menu=static_cast<QAction*>(obs_frontend_add_tools_menu_qaction("Rhythm Scene Director"));
    if(menu)QObject::connect(menu,&QAction::triggered,&timer,[this]{open();});
    setup_menu=static_cast<QAction*>(obs_frontend_add_tools_menu_qaction("Rhythm Setup"));
    if(setup_menu)QObject::connect(setup_menu,&QAction::triggered,&timer,[this]{open_setup();});
    obs_frontend_add_save_callback(save_cb,this);obs_frontend_add_event_callback(event_cb,this);
    signal_handler_add(obs_get_signal_handler(),"void jkps_game_state_changed(int state, int mode, bool connected)");
  }
  ~Director(){
    retired=true;stop_polling();if(setup_dialog)setup_dialog->reject();if(dialog)dialog->reject();
    obs_frontend_remove_event_callback(event_cb,this);obs_frontend_remove_save_callback(save_cb,this);
    if(setup_menu)delete setup_menu.data();
    if(menu)delete menu.data();
  }
};
std::unique_ptr<Director> director;
}
void director_start(){
  if(director||!qobject_cast<QApplication*>(QCoreApplication::instance())||!obs_frontend_get_main_window())return;
  director=std::make_unique<Director>();
}
void director_stop(){director.reset();}
}
