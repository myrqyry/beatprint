#include "rhythm_setup.hpp"
#include <QApplication>
#include <QMainWindow>
#include <QMenuBar>
#include <QMenu>
#include <QPushButton>
#include <QTimer>
#include <QLabel>
#include <iostream>
#include <stdexcept>
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(int argc,char** argv){
 try{
  QApplication app(argc,argv);QMainWindow window;
  auto* tools=window.menuBar()->addMenu("&Tools");
  auto* director=tools->addAction("Rhythm Scene Director");
  auto* after=tools->addAction("Aftermarket Rhythm Cue Triggers");
  int dispatched=0;
  QObject::connect(after,&QAction::triggered,&window,[&]{++dispatched;});
  QPointer<QDialog> active;
  bool examined=false;
  QTimer::singleShot(0,[&]{
    auto* d=active.data();if(!d)return;
    auto* a=d->findChild<QPushButton*>("jkpsSetupAftermarket");
    auto* t=d->findChild<QPushButton*>("jkpsSetupTimeline");
    auto* p=d->findChild<QPushButton*>("jkpsSetupDirector");
    auto* s=d->findChild<QLabel*>("jkpsSetupProviderStatus");
    examined=a&&a->isEnabled()&&t&&!t->isEnabled()&&p&&p->isEnabled()&&s&&s->text().contains("Disabled");
    if(examined)a->click();else d->reject();
  });
  auto chosen=jkps::choose_rhythm_setup(&window,director,"Disabled",false,false,active);
  check(examined&&chosen==after&&active.isNull()&&dispatched==0,"selection returns owner action only after closing");
  chosen->trigger();check(dispatched==1,"native owner action dispatched");
  auto* timeline=tools->addAction("Timeline Rhythm Triggers");
  timeline->setEnabled(false);
  check(!jkps::find_rhythm_action(&window,"Timeline Rhythm Triggers"),"disabled owner unavailable");
  timeline->setEnabled(true);
  check(jkps::find_rhythm_action(&window,"Timeline Rhythm Triggers")==timeline,"installed owner detected");
  auto* duplicate=tools->addAction("Timeline Rhythm Triggers");
  check(!jkps::find_rhythm_action(&window,"Timeline Rhythm Triggers"),"ambiguous action refused");
  delete duplicate;
  QTimer::singleShot(0,[&]{if(active)active->reject();});
  chosen=jkps::choose_rhythm_setup(&window,director,"Monitoring",true,false,active);
  check(!chosen&&dispatched==1,"cancel does not dispatch");
  std::cout<<"Native rhythm setup optional owner actions and cancel PASS\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
