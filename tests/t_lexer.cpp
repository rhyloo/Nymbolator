#include "lexer.hpp"
#include <QtTest>
#include <string>

namespace {
std::string dump(std::string_view src, std::vector<vv::LexError>* e = nullptr) {
  std::vector<vv::LexError> errs;
  std::string r;
  for (const auto& t : vv::lex(src, errs)) {
    static constexpr const char* names = "ICSNDE";
    r += names[static_cast<int>(t.kind)];
    r += ':';
    r += t.text;
    r += ' ';
  }
  if (e) *e = errs;
  return r;
}
}

class TLexer : public QObject {
  Q_OBJECT
private slots:
  void identifiersAndSpace() {
    QCOMPARE(dump(" \t\r\n\f\vab_1 Z9 @"), std::string("I:ab_1 I:Z9 D:@ E: "));
    QCOMPARE(dump("[{"), std::string("D:[ E: "));
  }
  void comments() {
    QCOMPARE(dump("a -- x\nb"), std::string("I:a I:b E: "));
    QCOMPARE(dump("a -- final"), std::string("I:a E: "));
    QCOMPARE(dump("a /* x\ny */ b"), std::string("I:a I:b E: "));
    std::vector<vv::LexError> e;
    QCOMPARE(dump("a /* x", &e), std::string("I:a E: "));
    QCOMPARE(e.size(), std::size_t(1));
    QCOMPARE(e[0].off, 2U);
    QCOMPARE(dump("a - b / c"), std::string("I:a D:- I:b D:/ I:c E: "));
  }
  void extendedAndStrings() {
    QCOMPARE(dump(R"(\a\\b\ "x""y" "")"), std::string(R"(I:\a\\b\ S:"x""y" S:"" E: )"));
    std::vector<vv::LexError> e;
    QCOMPARE(dump("\"abc\nd", &e), std::string("I:d E: "));
    QCOMPARE(e.size(), std::size_t(1));
    QCOMPARE(dump("\\abc", &e), std::string("E: "));
    QCOMPARE(dump("\"ab\"\"", &e), std::string("E: "));
  }
  void bitStrings() {
    QCOMPARE(dump(R"(x"FF" 8d"5" ub"01")"), std::string(R"(S:x"FF" S:8d"5" S:ub"01" E: )"));
  }
  void numbers() {
    QCOMPARE(dump("16#FF# 2#1_0#e3 1.5e-3 7 1e+2 3.x 4-1 1e 16#F"), std::string("N:16#FF# N:2#1_0#e3 N:1.5e-3 N:7 N:1e+2 N:3 D:. I:x N:4 D:- N:1 N:1e N:16#F E: "));
    QCOMPARE(dump("2-a 2e-a"), std::string("N:2 D:- I:a N:2e D:- I:a E: "));
  }
  void ticks() {
    QCOMPARE(dump("'0' a'range f(x)'length q'('1')"),
             std::string("C:'0' I:a D:' I:range I:f D:( I:x D:) D:' I:length I:q D:' D:( C:'1' D:) E: "));
    QCOMPARE(dump("'a"), std::string("D:' I:a E: "));
    QCOMPARE(dump(")'a'"), std::string("D:) D:' I:a D:' E: "));
  }
  void delimiters() {
    QCOMPARE(dump("=> <= := /= >= ** <> ?? ?= ?/= ?< ?<= ?> ?>= << >> & | ; , . ( ) ! ^ `"),
             std::string("D:=> D:<= D::= D:/= D:>= D:** D:<> D:?? D:?= D:?/= D:?< D:?<= D:?> D:?>= D:<< D:>> "
                         "D:& D:| D:; D:, D:. D:( D:) D:! D:^ D:` E: "));
    std::vector<vv::LexError> e;
    QCOMPARE(dump("a $ b \xc3\xb1", &e), std::string("I:a I:b E: "));
    QCOMPARE(e.size(), std::size_t(3));
    QCOMPARE(e[0].off, 2U);
  }
};

QTEST_GUILESS_MAIN(TLexer)
#include "t_lexer.moc"
