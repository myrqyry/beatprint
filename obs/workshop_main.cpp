#include "character_workshop.hpp"
#include <QApplication>
int main(int argc,char** argv){
  QApplication app(argc,argv);
  app.setApplicationName("JKPS Character Workshop"); // Preserve the application settings identity.
  app.setApplicationDisplayName("Beatprint Character Workshop");
  jkps::character_workshop({"Classic cat",jkps::Character{}},nullptr,true);
  return 0;
}
