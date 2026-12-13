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
  void builtins() {
    QStringList names;
    for (const auto& t : vv::pal::builtins()) names << QString::fromStdString(t.name);
    QCOMPARE(names, (QStringList{QStringLiteral("Claro"), QStringLiteral("Oscuro"), QStringLiteral("Monokai"), QStringLiteral("KiCad"), QStringLiteral("KiCad oscuro")}));
    QCOMPARE(vv::pal::current().name, std::string("Claro"));
    QCOMPARE(vv::pal::current().canvas, 0xF7F8FAU);
  }
  void pairs() {
    for (const auto& t : vv::pal::builtins()) {
      for (const auto& p : vv::pal::pairs(t)) {
        const double c = vv::pal::contrast(p.fg, p.bg);
        QVERIFY2(c >= p.min, qPrintable(QStringLiteral("%1: %2 sobre %3: %4 < %5")
                                            .arg(QString::fromStdString(t.name))
                                            .arg(p.fg, 6, 16, QLatin1Char('0'))
                                            .arg(p.bg, 6, 16, QLatin1Char('0'))
                                            .arg(c)
                                            .arg(p.min)));
      }
    }
  }
  void accentsDiffer() {
    for (const auto& t : vv::pal::builtins()) {
      const std::array<std::uint32_t, 3> acc{t.bus, t.warn, t.hi};
      for (std::size_t i = 0; i < acc.size(); ++i) {
        for (std::size_t j = i + 1; j < acc.size(); ++j) {
          const QColor a = QColor::fromRgb(acc.at(i));
          const QColor b = QColor::fromRgb(acc.at(j));
          const int dh = qAbs(a.hslHue() - b.hslHue());
          QVERIFY2(qMin(dh, 360 - dh) >= 30, t.name.c_str());
          QVERIFY2(qAbs(vv::pal::luminance(acc.at(i)) - vv::pal::luminance(acc.at(j))) >= 0.05, t.name.c_str());
        }
      }
    }
  }
  void userThemes() {
    QTemporaryDir d;
    const auto put = [&](const char* n, const char* text) {
      QFile f(d.filePath(QString::fromUtf8(n)));
      QVERIFY(f.open(QIODevice::WriteOnly));
      f.write(text);
    };
    put("a.ini", "nombre = Mío\nbase = OSCURO\nbus = #FF00FF\nwarn = nope\nxyz = #000000\nhi = #12345\nframe = #+12345\nbit = #GGGGGG\nipText = 1234567\ncomment = #0A0B0C\n");
    put("b.ini", "base = Inexistente\ncanvas = #010203\n");
    put("c.txt", "nombre = X\n");
    const auto ts = vv::pal::load(d.path().toStdString());
    QCOMPARE(ts.size(), std::size_t(2));
    const auto& dark = vv::pal::builtins()[1];
    QCOMPARE(ts[0].name, std::string("Mío"));
    QCOMPARE(ts[0].bus, 0xFF00FFU);
    QCOMPARE(ts[0].warn, dark.warn);
    QCOMPARE(ts[0].hi, dark.hi);
    QCOMPARE(ts[0].frame, dark.frame);
    QCOMPARE(ts[0].bit, dark.bit);
    QCOMPARE(ts[0].canvas, dark.canvas);
    QCOMPARE(ts[0].comment, 0x0A0B0CU);
    QCOMPARE(ts[0].keyword, dark.keyword);
    QCOMPARE(ts[1].name, std::string("b"));
    QCOMPARE(ts[1].canvas, 0x010203U);
    QCOMPARE(ts[1].frame, vv::pal::builtins()[0].frame);
    QVERIFY(vv::pal::load(d.filePath(QStringLiteral("nope")).toStdString()).empty());
  }
  void use() {
    vv::pal::use(vv::pal::builtins()[1]);
    QCOMPARE(vv::pal::current().name, std::string("Oscuro"));
    QCOMPARE(vv::pal::current().canvas, 0x1E2228U);
    vv::pal::use(vv::pal::builtins()[0]);
    QCOMPARE(vv::pal::current().name, std::string("Claro"));
  }
};

QTEST_GUILESS_MAIN(TPalette)
#include "t_palette.moc"
