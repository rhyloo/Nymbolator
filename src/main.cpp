#include "window.hpp"
#include <QApplication>

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  MainWindow w;
  w.show();
  w.start(QApplication::arguments());
  return QApplication::exec();
}
