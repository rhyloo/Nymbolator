#include "expr.hpp"
#include "lexer.hpp"
#include "text.hpp"
#include <algorithm>
#include <limits>

namespace vv {

namespace {

constexpr int maxDepth = 64;
constexpr long long ten = 10;

class Eval {
public:
  Eval(std::string_view text, const Env& env) : env_(env) {
    std::vector<LexError> errs;
    toks_ = lex(text, errs);
    ok_ = errs.empty();
  }

  std::optional<long long> run() {
    const long long v = sum(0);
    if (!ok_ || toks_[i_].kind != Tok::End) return std::nullopt;
    return v;
  }

private:
  [[nodiscard]] bool is(std::string_view t) const { return toks_[i_].kind != Tok::End && ci_equal(toks_[i_].text, t); }
  bool take(std::string_view t) {
    if (!is(t)) return false;
    ++i_;
    return true;
  }
  long long fail() {
    ok_ = false;
    return 0;
  }
  long long check(bool overflow, long long r) { return overflow ? fail() : r; }

  long long sum(int d) {
    long long v = prod(d);
    while (ok_ && (is("+") || is("-"))) {
      const bool add = take("+");
      if (!add) ++i_;
      const long long w = prod(d);
      long long r = 0;
      v = check(add ? __builtin_add_overflow(v, w, &r) : __builtin_sub_overflow(v, w, &r), r);
    }
    return v;
  }

  long long prod(int d) {
    long long v = pow(d);
    while (ok_ && (is("*") || is("/") || is("mod") || is("rem"))) {
      const std::string_view op = toks_[i_++].text;
      const long long w = pow(d);
      long long r = 0;
      if (op == "*") {
        v = check(__builtin_mul_overflow(v, w, &r), r);
      } else if (w == 0 || (v == std::numeric_limits<long long>::min() && w == -1)) {
        v = fail();
      } else if (op == "/") {
        v = v / w;
      } else {
        const long long m = v % w;
        v = ci_equal(op, "rem") || m == 0 || (m < 0) == (w < 0) ? m : m + w;
      }
    }
    return v;
  }

  long long pow(int d) {
    const long long b = unary(d);
    if (!ok_ || !take("**")) return b;
    long long e = pow(d + 1);
    if (e < 0) return fail();
    long long r = 1;
    long long base = b;
    while (ok_ && e > 0) {
      if ((e & 1) != 0) r = check(__builtin_mul_overflow(r, base, &r), r);
      e >>= 1;
      if (e > 0) base = check(__builtin_mul_overflow(base, base, &base), base);
    }
    return r;
  }

  long long unary(int d) {
    if (d > maxDepth) return fail();
    if (take("+")) return unary(d + 1);
    if (take("-")) {
      const long long v = unary(d + 1);
      long long r = 0;
      return check(__builtin_sub_overflow(0LL, v, &r), r);
    }
    return atom(d);
  }

  long long atom(int d) {
    const Token& t = toks_[i_];
    if (take("(")) {
      const long long v = sum(d + 1);
      return take(")") ? v : fail();
    }
    if (t.kind == Tok::End) return fail();
    ++i_;
    if (t.kind == Tok::Num) {
      long long v = 0;
      for (const char c : t.text) {
        if (c == '_') continue;
        if (c < '0' || c > '9' || __builtin_mul_overflow(v, ten, &v) || __builtin_add_overflow(v, c - '0', &v)) return fail();
      }
      return v;
    }
    const auto it = std::find_if(env_.begin(), env_.end(), [&](const auto& e) { return t.kind == Tok::Id && ci_equal(e.first, t.text); });
    return it == env_.end() ? fail() : it->second;
  }

  const Env& env_;
  std::vector<Token> toks_;
  std::size_t i_ = 0;
  bool ok_ = true;
};

}

std::optional<long long> eval(std::string_view text, const Env& env) { return Eval(text, env).run(); }

}
