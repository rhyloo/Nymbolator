#include "expr.hpp"
#include <QtTest>

namespace {
long long ev(const char* t, const vv::Env& env = {}) { return vv::eval(t, env).value_or(-999999); }
bool bad(const char* t, const vv::Env& env = {}) { return !vv::eval(t, env).has_value(); }
}

class TExpr : public QObject {
  Q_OBJECT
private slots:
  void arithmetic() {
    QCOMPARE(ev("7"), 7LL);
    QCOMPARE(ev("1_000"), 1000LL);
    QCOMPARE(ev("2 + 3 * 4"), 14LL);
    QCOMPARE(ev("(2 + 3) * 4"), 20LL);
    QCOMPARE(ev("10 - 2 - 3"), 5LL);
    QCOMPARE(ev("2 ** 3 ** 2"), 512LL);
    QCOMPARE(ev("2 ** 0"), 1LL);
    QCOMPARE(ev("0 ** 70"), 0LL);
    QCOMPARE(ev("2 ** 62"), 4611686018427387904LL);
    QCOMPARE(ev("1 ** 9223372036854775807"), 1LL);
    QCOMPARE(ev("(-1) ** 9223372036854775807"), -1LL);
    QCOMPARE(ev("(-2) ** 3"), -8LL);
    QCOMPARE(ev("-2 * +3"), -6LL);
    QCOMPARE(ev("- - 4"), 4LL);
    QCOMPARE(ev("7 / 2"), 3LL);
    QCOMPARE(ev("-7 / 2"), -3LL);
    QCOMPARE(ev("7 mod 3"), 1LL);
    QCOMPARE(ev("-7 mod 3"), 2LL);
    QCOMPARE(ev("7 mod -3"), -2LL);
    QCOMPARE(ev("-6 mod 3"), 0LL);
    QCOMPARE(ev("-7 MOD -3"), -1LL);
    QCOMPARE(ev("-7 rem 3"), -1LL);
    QCOMPARE(ev("7 REM -3"), 1LL);
    QCOMPARE(ev("(-9223372036854775807 - 1) / 2"), -4611686018427387904LL);
  }
  void names() {
    const vv::Env env{{"N", 8}, {"width", 3}};
    QCOMPARE(ev("N-1", env), 7LL);
    QCOMPARE(ev("n * WIDTH", env), 24LL);
    QVERIFY(bad("M - 1", env));
    QVERIFY(bad("'1'", env));
  }
  void failures() {
    for (const char* t : {"", "(", "(1", "1)", "1 +", "* 2", "1 2", "f(1)", "a'length", "16#FF#", "1.5", "1e3", "x\"0F\"", "2 ** -1", "1 / 0", "1 mod 0", "1 rem 0",
                          "9223372036854775807 + 1", "-9223372036854775807 - 2", "4611686018427387904 * 2", "2 ** 63", "99999999999999999999", "9223372036854775808", "- (-9223372036854775807 - 1)",
                          "(-9223372036854775807 - 1) / -1", "'1'", "1 $ 2"})
      QVERIFY2(bad(t), t);
    std::string deep(100, '-');
    QVERIFY(bad((deep + "1").c_str()));
    std::string nest(100, '(');
    QVERIFY(bad((nest + "1" + std::string(100, ')')).c_str()));
    QCOMPARE(ev(std::string(30, '(').append("1").append(30, ')').c_str()), 1LL);
  }
};

QTEST_GUILESS_MAIN(TExpr)
#include "t_expr.moc"
