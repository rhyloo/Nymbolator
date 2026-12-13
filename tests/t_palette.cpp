#include "palette.hpp"
#include <QColor>
#include <QtTest>

class TPalette : public QObject {
  Q_OBJECT
private slots:
  void extremes() {
    QCOMPARE(vv::pal::contrast(0x000000, 0xFFFFFF), 21.0);
    QCOMPARE(vv::pal::contrast(0xFFFFFF, 0x000000), 21.0);
    QCOMPARE(vv::pal::contrast(0x777777, 0x777777), 1.0);
    QVERIFY(qAbs(vv::pal::luminance(0x010101) - 1.0 / 255 / 12.92) < 1e-9);
  }
  void pairs() {
    for (const auto& p : vv::pal::pairs) {
      const double c = vv::pal::contrast(p.fg, p.bg);
      QVERIFY2(c >= p.min, qPrintable(QStringLiteral("%1 sobre %2: %3 < %4").arg(p.fg, 6, 16, QLatin1Char('0')).arg(p.bg, 6, 16, QLatin1Char('0')).arg(c).arg(p.min)));
    }
  }
  void accentsDiffer() {
    const std::array<std::uint32_t, 3> acc{vv::pal::bus, vv::pal::warn, vv::pal::hi};
    for (std::size_t i = 0; i < acc.size(); ++i) {
      for (std::size_t j = i + 1; j < acc.size(); ++j) {
        const QColor a = QColor::fromRgb(acc.at(i));
        const QColor b = QColor::fromRgb(acc.at(j));
        const int dh = qAbs(a.hslHue() - b.hslHue());
        QVERIFY(qMin(dh, 360 - dh) >= 30);
        QVERIFY(qAbs(vv::pal::luminance(acc.at(i)) - vv::pal::luminance(acc.at(j))) >= 0.05);
      }
    }
  }
};

QTEST_GUILESS_MAIN(TPalette)
#include "t_palette.moc"
