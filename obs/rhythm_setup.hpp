#pragma once
#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>
#include <QSet>
#include <functional>

namespace jkps {
// Discover existing native menu actions, not private config files or plugin
// symbols. Exact titles are the compatibility boundary for older consumers.
inline QPointer<QAction> find_rhythm_action(QMainWindow* window,const QString& title){
  if(!window)return {};
  QSet<QMenu*> visited;
  QSet<QAction*> matches;
  std::function<void(const QList<QAction*>&)> visit=[&](const auto& actions){
    for(auto* action:actions){
      if(!action||!action->isVisible())continue;
      if(auto* menu=action->menu()){
        if(!visited.contains(menu)){visited.insert(menu);visit(menu->actions());}
      }else if(action->text()==title)matches.insert(action);
    }
  };
  visit(window->menuBar()->actions());
  if(matches.size()!=1)return {};
  auto* action=*matches.begin();
  return action->isEnabled()?QPointer<QAction>(action):QPointer<QAction>{};
}
inline QPointer<QAction> choose_rhythm_setup(QMainWindow* window,QAction* director,
    const QString& status,bool monitoring,bool automation,QPointer<QDialog>& active){
  QDialog dialog(window);
  active=&dialog;
  dialog.setObjectName("jkpsRhythmSetup");
  dialog.setWindowTitle("Rhythm Setup");
  auto* root=new QVBoxLayout(&dialog);
  auto* intro=new QLabel("Configure game-state monitoring once in Rhythm Scene Director, then set up optional scene, cue and timeline actions in their owning plugins. Each dialog saves its own scene-collection settings.");
  intro->setWordWrap(true);root->addWidget(intro);
  auto* provider=new QLabel(QString("Provider at opening: %1\n%2").arg(
      automation?"Scene automation enabled":monitoring?"Monitoring only":"Disabled",status));
  provider->setObjectName("jkpsSetupProviderStatus");
  provider->setWordWrap(true);root->addWidget(provider);
  QPointer<QAction> selected;
  auto add=[&](const QString& title,const QString& description,const char* name,QPointer<QAction> action){
    auto* button=new QPushButton(title);button->setObjectName(name);
    button->setEnabled(action&&action->isEnabled());
    root->addWidget(button);
    auto* info=new QLabel(description+(button->isEnabled()?QString{}:"\nConfiguration action unavailable."));
    info->setWordWrap(true);root->addWidget(info);
    QObject::connect(button,&QPushButton::clicked,&dialog,[&,action]{
      if(action&&action->isEnabled()){selected=action;dialog.accept();}
    });
  };
  add("1. Telemetry and scene rules","Select tosu or StreamCompanion, test the provider, and enable monitor-only or scene automation.","jkpsSetupDirector",director);
  add("2. Aftermarket cue triggers","Map game states and modes to existing native cues.","jkpsSetupAftermarket",find_rhythm_action(window,"Aftermarket Rhythm Cue Triggers"));
  add("3. Timeline playback triggers","Map game states and modes to Timeline start and stop actions.","jkpsSetupTimeline",find_rhythm_action(window,"Timeline Rhythm Triggers"));
  auto* note=new QLabel("This launcher does not enable automation, pause active rules, create cues or change scenes. Existing rules may continue running while it is open. Missing actions can indicate an older, absent or unavailable plugin.");
  note->setWordWrap(true);root->addWidget(note);
  auto* buttons=new QDialogButtonBox(QDialogButtonBox::Close);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  root->addWidget(buttons);
  dialog.resize(520,410);
  const bool accepted=dialog.exec()==QDialog::Accepted;
  active.clear();
  return accepted?selected:QPointer<QAction>{};
}
}
