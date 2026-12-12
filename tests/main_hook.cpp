#include <QCoreApplication>
#include <QTimer>

static void quitSoon() { QTimer::singleShot(0, QCoreApplication::instance(), &QCoreApplication::quit); }
Q_COREAPP_STARTUP_FUNCTION(quitSoon)
