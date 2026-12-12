#include "window.hpp"
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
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
  return failures;
}
