#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "core/core.h"
int main(int argc, char** argv) {
  QGuiApplication app(argc, argv);
  Core core;
  QQmlApplicationEngine e;
  e.rootContext()->setContextProperty("Core", &core);
  e.load(QUrl("qrc:/Main.qml"));
  return e.rootObjects().isEmpty() ? 1 : app.exec();
}
