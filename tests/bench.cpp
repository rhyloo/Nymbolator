#include "window.hpp"
#include <QApplication>
#include <QFile>
#include <cstdio>
#include <map>
#include <string>

static long rssKib() {
  QFile f(QStringLiteral("/proc/self/status"));
  if (!f.open(QIODevice::ReadOnly)) return -1;
  for (const QByteArray& l : f.readAll().split('\n'))
    if (l.startsWith("VmRSS:")) return l.mid(6).trimmed().split(' ').first().toLong();
  return -1;
}

static std::map<std::string, double> baseline(const char* path) {
  std::map<std::string, double> m;
  QFile f(QString::fromLocal8Bit(path));
  if (f.open(QIODevice::ReadOnly))
    for (const QByteArray& l : f.readAll().split('\n')) {
      const auto p = l.split(' ');
      if (p.size() == 2) m[p[0].toStdString()] = p[1].toDouble();
    }
  return m;
}

static int report(const std::map<std::string, double>& base, const char* key, double v) {
  std::printf("%s %.0f\n", key, v);
  const auto it = base.find(key);
  if (it != base.end() && v > it->second * 1.05)
    std::printf("AVISO: %s empeora > 5 %% sobre %.0f: justificar en el plan\n", key, it->second);
  return 0;
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  const auto base = baseline(argc > 1 ? argv[1] : "");
  MainWindow w;
  w.resize(1280, 800);
  w.show();
  QApplication::processEvents();
  report(base, "rss_empty_kib", static_cast<double>(rssKib()));
  return 0;
}
