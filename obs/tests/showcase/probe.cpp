// Native OBS showcase, used in isolated Xvfb only.
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QApplication>
#include <QMainWindow>
#include <QDialog>
#include <QPushButton>
#include <QAction>
#include <QTimer>
#include <QTest>
#include <QFile>
#include <QScreen>
#include <QCursor>
#include <QFontInfo>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <functional>
OBS_DECLARE_MODULE()
static QMainWindow* win;
static QString out;
static int fails=0, shots=0;
static void check(const char* n,bool pass){blog(pass?LOG_INFO:LOG_ERROR,"BEATPRINT_SHOWCASE %s=%d",n,pass);if(!pass)++fails;}
static void shot(QWidget* widget,const QString& name,bool screen=false){
    if(!widget){check(qPrintable(name),false);return;}
    QTest::qWait(250);QCursor::setPos(1598,998);
    auto p=screen?widget->screen()->grabWindow(widget->winId()):widget->grab();
    bool pass=!p.isNull()&&p.width()>100&&p.height()>70&&p.save(out+"/"+name+".png");
    check(qPrintable(name),pass);if(pass)++shots;
}
static void scene(const char* n,const char* file){
    auto* s=obs_get_source_by_name(n);check(n,s!=nullptr);if(!s)return;
    obs_frontend_set_current_scene(s);obs_source_release(s);QTest::qWait(1800);shot(win,file,true);
}
static QDialog* visibleDialog(const QString& part){
    for(auto* w:QApplication::topLevelWidgets())if(w->isVisible())if(auto* d=qobject_cast<QDialog*>(w);d&&d->windowTitle().contains(part,Qt::CaseInsensitive))return d;
    return nullptr;
}
static void dialog(const QString& title,const QString& file,std::function<void()> open){
    bool found=false;
    QTimer::singleShot(900,win,[&]{
        auto* d=visibleDialog(title);
        found=d!=nullptr;if(d){d->raise();d->activateWindow();if(file=="overlay-properties")d->resize(920,760);QTest::qWait(450);shot(d,file,true);d->reject();}
    });
    open();QTest::qWait(1350);check(qPrintable("dialog-"+file),found);
}
static void run(){
    win=static_cast<QMainWindow*>(obs_frontend_get_main_window());out=qEnvironmentVariable("BEATPRINT_SHOTS");
    win->resize(1530,900);win->move(20,20);win->show();
    check("Colorway Bricolage",QFontInfo(qApp->font()).family()=="Bricolage Grotesque"||QFontInfo(win->font()).family()=="Bricolage Grotesque");
    auto* parent=obs_get_source_by_name("Four-key rhythm input");auto* cat=obs_get_source_by_name("Little companion");
    check("native sources",parent&&cat);
    Display* disp=XOpenDisplay(nullptr);check("isolated X11",disp!=nullptr);
    QTimer taps;int i=0;KeyCode last=0;KeySym symbols[]={XK_d,XK_f,XK_j,XK_k};
    QObject::connect(&taps,&QTimer::timeout,win,[&]{
        if(!disp)return;if(last)XTestFakeKeyEvent(disp,last,False,0);
        last=XKeysymToKeycode(disp,symbols[(i*3+i/7)%4]);XTestFakeKeyEvent(disp,last,True,0);XFlush(disp);++i;
    });
    taps.start(105);QTest::qWait(6500);
    scene("Session overview","studio");scene("Chart lab","chart-clock");scene("Companion corner","companions");scene("Practice desk","practice");
    taps.stop();if(disp){if(last)XTestFakeKeyEvent(disp,last,False,0);XSync(disp,False);XCloseDisplay(disp);}
    scene("Session overview","overview-idle");
    if(parent){
        dialog("Properties","overlay-properties",[&]{obs_frontend_open_source_properties(parent);});
        auto* p=obs_source_properties(parent);
        if(p){
            auto* b=obs_properties_get(p,"visual_layout");check("layout property",b!=nullptr);
            if(b)dialog("Visual layout editor","layout-editor",[&]{obs_property_button_clicked(b,obs_obj_get_data(parent));});
            auto* h=obs_properties_get(p,"hud_setup");check("HUD setup property",h!=nullptr);
            if(h)dialog("linked HUD","linked-hud",[&]{obs_property_button_clicked(h,obs_obj_get_data(parent));});
            obs_properties_destroy(p);
        }
    }
    if(cat){
        auto* p=obs_source_properties(cat);if(p){
            auto* b=obs_properties_get(p,"character_workshop");check("workshop property",b!=nullptr);
            if(b)dialog("Character Workshop","character-workshop",[&]{obs_property_button_clicked(b,obs_obj_get_data(cat));});
            obs_properties_destroy(p);
        }
    }
    for(auto* a:win->findChildren<QAction*>())if(a->text()=="Rhythm Scene Director"){dialog("Rhythm Scene Director","scene-director",[&]{a->trigger();});break;}
    if(parent)obs_source_release(parent);if(cat)obs_source_release(cat);
    QFile receipt(out+"/receipt.txt");receipt.open(QIODevice::WriteOnly);receipt.write(fails?"FAIL\n":"PASS\n");receipt.close();
    blog(LOG_INFO,"BEATPRINT_SHOWCASE captures=%d failures=%d",shots,fails);
    win->close();
}
static void event(enum obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(900,qApp,run);}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
