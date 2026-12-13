#include "window.hpp"
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QMouseEvent>
#include <QProcess>
#include <QWheelEvent>
#include <functional>
#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace {

long rssKib() {
  QFile f(QStringLiteral("/proc/self/status"));
  if (!f.open(QIODevice::ReadOnly)) return -1;
  for (const QByteArray& l : f.readAll().split('\n'))
    if (l.startsWith("VmRSS:")) return l.mid(6).trimmed().split(' ').first().toLong();
  return -1;
}

std::map<std::string, double> baseline(const QString& path) {
  std::map<std::string, double> m;
  QFile f(path);
  if (f.open(QIODevice::ReadOnly))
    for (const QByteArray& l : f.readAll().split('\n')) {
      const auto p = l.split(' ');
      if (p.size() == 2) m[p[0].toStdString()] = p[1].toDouble();
    }
  return m;
}

int failures = 0;

void report(const std::map<std::string, double>& base, const char* key, double v, double limit) {
  std::printf("%s %.0f\n", key, v);
  const auto it = base.find(key);
  if (it != base.end() && v > it->second * 1.05)
    std::printf("AVISO: %s empeora > 5 %% sobre %.0f: justificar en el plan\n", key, it->second);
  if (limit > 0 && v > limit) {
    std::printf("FALLO: %s %.0f > %.0f\n", key, v, limit);
    ++failures;
  }
}

}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  const QStringList args = QCoreApplication::arguments();
  const QString fixture = args.value(2);
  if (qEnvironmentVariableIsSet("VV_BENCH_CHILD")) {
    MainWindow w;
    w.resize(1280, 800);
    w.show();
    w.load(fixture);
    w.view()->repaint();
    std::printf("painted\n");
    std::fflush(stdout);
    return 0;
  }
  const auto base = baseline(args.value(1));
  std::vector<double> loads;
  for (int i = 0; i < 5; ++i) {
    QProcess child;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("VV_BENCH_CHILD"), QStringLiteral("1"));
    child.setProcessEnvironment(env);
    QElapsedTimer t;
    t.start();
    child.start(QCoreApplication::applicationFilePath(), {args.value(1), fixture});
    while (!child.canReadLine() && child.waitForReadyRead(10000)) {
    }
    loads.push_back(static_cast<double>(t.nsecsElapsed()) / 1e6);
    child.waitForFinished();
  }
  std::sort(loads.begin(), loads.end());
  report(base, "load_ms", loads[loads.size() / 2], 150);
  MainWindow w;
  w.resize(1280, 800);
  w.show();
  QApplication::processEvents();
  w.view()->repaint();
  const long empty = rssKib();
  report(base, "rss_empty_kib", static_cast<double>(empty), 0);
  w.load(fixture);
  w.view()->repaint();
  QApplication::processEvents();
  report(base, "rss_delta_kib", static_cast<double>(rssKib() - empty), 8 * 1024);
  DiagramView* v = w.view();
  double worst = 0;
  const auto frame = [&](const std::function<void()>& act) {
    QElapsedTimer t;
    t.start();
    act();
    v->repaint();
    worst = std::max(worst, static_cast<double>(t.nsecsElapsed()) / 1e3);
  };
  const QPointF c(400, 300);
  for (int i = 0; i < 50; ++i)
    frame([&] {
      QWheelEvent e(c, v->mapToGlobal(c), {}, {0, i < 25 ? 120 : -120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
      QCoreApplication::sendEvent(v, &e);
    });
  QMouseEvent press(QEvent::MouseButtonPress, QPointF(2, 2), v->mapToGlobal(QPointF(2, 2)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QCoreApplication::sendEvent(v, &press);
  for (int i = 0; i < 50; ++i)
    frame([&] {
      const QPointF p(2 + i * 3, 2 + i * 2);
      QMouseEvent e(QEvent::MouseMove, p, v->mapToGlobal(p), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
      QCoreApplication::sendEvent(v, &e);
    });
  frame([&] { w.enter(3); });
  frame([&] { w.enter(1); });
  frame([&] { w.up(); });
  frame([&] { w.up(); });
  const auto& nets = w.level().nets;
  const int clk = static_cast<int>(std::find_if(nets.begin(), nets.end(), [](const vv::Net& n) { return n.name == "clk"; }) - nets.begin());
  frame([&] { v->selectNet(clk); });
  frame([&] { v->select(-1); });
  report(base, "frame_max_us", worst, 16000);
  return failures;
}
