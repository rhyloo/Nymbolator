#include "text.hpp"
#include <QtTest>

class TText : public QObject {
  Q_OBJECT
private slots:
  void caseInsensitive() {
    QVERIFY(vv::ci_equal("Hex_Decoder1", "hex_decoder1"));
    QVERIFY(!vv::ci_equal("hex", "hexa"));
    QVERIFY(!vv::ci_equal("abc", "abd"));
    QVERIFY(vv::ci_less("ABC", "abd"));
    QVERIFY(!vv::ci_less("abd", "ABC"));
    QVERIFY(vv::ci_less("ab", "ABC"));
    QVERIFY(!vv::ci_less("top", "TOP"));
  }
  void extendedIdentifiers() {
    QVERIFY(vv::ci_equal("\\Bus\\", "\\Bus\\"));
    QVERIFY(!vv::ci_equal("\\Bus\\", "\\bus\\"));
    QVERIFY(!vv::ci_equal("bus", "\\bus\\"));
    QVERIFY(vv::ci_less("\\B\\", "\\b\\"));
    QVERIFY(vv::ci_less("a", "\\a\\") == (std::string_view("a") < std::string_view("\\a\\")));
    QVERIFY(!vv::extended(""));
  }
  void lines() {
    const vv::LineIndex li("ab\ncd\n\nx");
    QCOMPARE(li.line(0), 1U);
    QCOMPARE(li.line(2), 1U);
    QCOMPARE(li.line(3), 2U);
    QCOMPARE(li.line(6), 3U);
    QCOMPARE(li.line(7), 4U);
    QCOMPARE(li.line(100), 4U);
  }
};

QTEST_GUILESS_MAIN(TText)
#include "t_text.moc"
