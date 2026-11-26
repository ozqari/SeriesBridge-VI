#include <QApplication>

#include "MainWindow.h"

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  app.setApplicationName("SeriesBridge");
  app.setOrganizationName("SeriesBridge research");
  MainWindow w;
  w.show();
  return app.exec();
}
