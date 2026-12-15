// Test-only frontend module. Never installed by CMake.
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QApplication>
#include <QTimer>
#include <QFile>
#include "rhythm_setup.hpp"
OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("jkps-rhythm-setup-probe","en-US")
namespace {
QTimer* timer=nullptr;
void probe(){
  const auto path=qEnvironmentVariable("JKPS_SETUP_PROBE_RESULT");
  if(path.isEmpty()||QFile::exists(path))return;
  auto* window=qobject_cast<QMainWindow*>(static_cast<QWidget*>(obs_frontend_get_main_window()));
  auto hub=jkps::find_rhythm_action(window,"Rhythm Setup");
  bool ok=bool(hub);
  const bool interop=qEnvironmentVariableIntValue("JKPS_SETUP_PROBE_INTEROP")!=0;
  auto invoke=[&](const char* object,const char* title,bool available){
    QObject scope; // cancel delayed callbacks even if a dialog fails to open
    bool selected=false,owner_opened=false,returned=false;
    QTimer::singleShot(80,&scope,[&]{
      auto* dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto* button=dialog?dialog->findChild<QPushButton*>(object):nullptr;
      if(!dialog||dialog->objectName()!="jkpsRhythmSetup"||!button||button->isEnabled()!=available){
        if(dialog)dialog->reject();
        return;
      }
      selected=true;
      if(!available){dialog->reject();return;}
      QTimer::singleShot(80,&scope,[&]{
        auto* owner=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        owner_opened=owner&&owner->windowTitle()==title;
        if(owner)owner->reject();
        QTimer::singleShot(80,&scope,[&]{
          auto* next=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          returned=next&&next->objectName()=="jkpsRhythmSetup";
          if(next)next->reject();
        });
      });
      button->click();
    });
    hub->trigger();
    return selected&&(!available||(owner_opened&&returned));
  };
  if(ok){
    ok=invoke("jkpsSetupDirector","Rhythm Scene Director",true);
    ok=ok&&hub&&invoke("jkpsSetupAftermarket","Aftermarket Rhythm Cue Triggers",interop);
    ok=ok&&hub&&invoke("jkpsSetupTimeline","Timeline Rhythm Triggers",interop);
  }
  QFile result(path);
  if(result.open(QIODevice::WriteOnly))result.write(ok?"PASS":"FAIL");
  blog(ok?LOG_INFO:LOG_ERROR,"[rhythm-setup-probe] actual frontend owner dialogs %s",ok?"PASS":"FAIL");
}
void event(obs_frontend_event e,void*){
  if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING&&timer)timer->start(350);
}
}
bool obs_module_load(){
  if(qEnvironmentVariableIsEmpty("JKPS_SETUP_PROBE_RESULT"))return true;
  timer=new QTimer;timer->setSingleShot(true);
  QObject::connect(timer,&QTimer::timeout,timer,probe);
  obs_frontend_add_event_callback(event,nullptr);
  return true;
}
void obs_module_unload(){
  if(timer){obs_frontend_remove_event_callback(event,nullptr);delete timer;timer=nullptr;}
}
