#include "parser.hpp"
#include "lexer.hpp"
#include "text.hpp"
#include <algorithm>
#include <charconv>
#include <utility>

namespace vv {
namespace {

bool number(const Token& t, std::uint32_t& v) {
  const auto r = std::from_chars(t.text.data(), t.text.data() + t.text.size(), v);
  return t.kind == Tok::Num && r.ptr == t.text.data() + t.text.size();
}

class Parser {
public:
  Parser(std::string_view src, std::uint32_t file, Ast& ast) : src_(src), file_(file), ast_(ast) {
    std::vector<LexError> errs;
    toks_ = lex(src, errs);
    for (const auto& e : errs) notes_.push_back({e.off, std::string(e.msg)});
  }

  std::vector<Note> run() {
    while (!end()) {
      if (kw("entity")) {
        entity();
      } else if (kwIn({"package", "configuration", "context"})) {
        unit();
      } else {
        skipStmt();
      }
      if (failed_) recover();
    }
    return std::move(notes_);
  }

private:
  [[nodiscard]] const Token& cur() const { return failed_ ? toks_.back() : toks_[pos_]; }
  [[nodiscard]] bool end() const { return cur().kind == Tok::End; }
  [[nodiscard]] bool kwAt(std::size_t i, std::string_view k) const {
    return !failed_ && toks_[i].kind == Tok::Id && ci_equal(toks_[i].text, k);
  }
  [[nodiscard]] bool kw(std::string_view k) const { return kwAt(pos_, k); }
  [[nodiscard]] bool kwIn(std::initializer_list<std::string_view> ks) const {
    return std::any_of(ks.begin(), ks.end(), [&](std::string_view k) { return kw(k); });
  }
  [[nodiscard]] bool delim(std::string_view d) const { return cur().kind == Tok::Delim && cur().text == d; }
  void next() { pos_ += static_cast<std::size_t>(!end()); }
  bool acceptKw(std::string_view k) {
    const bool r = kw(k);
    if (r) next();
    return r;
  }
  bool acceptD(std::string_view d) {
    const bool r = delim(d);
    if (r) next();
    return r;
  }
  void fail(std::string_view what) {
    if (!failed_) err_ = {toks_[pos_].off, "se esperaba " + std::string(what)};
    failed_ = true;
  }
  void expectKw(std::string_view k) {
    if (!acceptKw(k)) fail(k);
  }
  void expectD(std::string_view d) {
    if (!acceptD(d)) fail(d);
  }
  std::string_view ident() {
    const Token t = cur();
    if (t.kind != Tok::Id) fail("un identificador");
    next();
    return t.text;
  }
  [[nodiscard]] std::string_view span(std::size_t b, std::size_t e) const {
    if (failed_ || b >= e) return {};
    const auto o = toks_[b].off;
    return src_.substr(o, toks_[e - 1].off + toks_[e - 1].text.size() - o);
  }
  void skipBalanced(bool assign = false) {
    int depth = 0;
    while (!end() && !(depth == 0 && (delim(";") || (assign && delim(":="))))) {
      depth += static_cast<int>(delim("(")) - static_cast<int>(delim(")"));
      if (depth < 0) return;
      next();
    }
  }
  void skipStmt() {
    skipBalanced();
    next();
  }
  void recover() {
    notes_.push_back(err_);
    failed_ = false;
    next();
    while (!end() && !(toks_[pos_ - 1].text == ";" && kwIn({"entity", "architecture", "package", "configuration", "context"})))
      next();
  }
  void unit() {
    next();
    acceptKw("body");
    const std::string_view name = ident();
    if (!kw("is") || kwAt(pos_ + 1, "new")) {
      skipStmt();
      return;
    }
    while (!end()) {
      if (!acceptKw("end")) {
        next();
      } else if (kwIn({"package", "configuration", "context", name}) || delim(";")) {
        skipStmt();
        return;
      }
    }
  }
  Dir mode() {
    if (acceptKw("in")) return Dir::In;
    if (acceptKw("out")) return Dir::Out;
    if (acceptKw("inout")) return Dir::Inout;
    if (acceptKw("buffer")) return Dir::Buffer;
    if (acceptKw("linkage")) return Dir::Unknown;
    return Dir::In;
  }
  void range(Port& p, std::size_t b, std::size_t e) const {
    const auto open = std::find_if(toks_.begin() + static_cast<std::ptrdiff_t>(b), toks_.begin() + static_cast<std::ptrdiff_t>(e),
                                   [](const Token& t) { return t.text == "("; });
    if (open == toks_.begin() + static_cast<std::ptrdiff_t>(e)) return;
    const auto ob = static_cast<std::size_t>(open - toks_.begin()) + 1;
    std::size_t ce = ob;
    int depth = 1;
    for (; ce < e; ++ce) {
      depth += static_cast<int>(toks_[ce].text == "(") - static_cast<int>(toks_[ce].text == ")");
      if (depth == 0) break;
      p.bus = p.bus || (depth == 1 && toks_[ce].kind == Tok::Id && (ci_equal(toks_[ce].text, "downto") || ci_equal(toks_[ce].text, "to")));
    }
    if (!p.bus) return;
    p.range = span(ob, ce);
    std::uint32_t a = 0;
    std::uint32_t z = 0;
    if (ce - ob == 3 && number(toks_[ob], a) && number(toks_[ob + 2], z)) p.width = (a > z ? a - z : z - a) + 1;
  }
  void iface(std::vector<Port>& out) {
    expectD("(");
    while (!end() && !delim(")")) {
      if (kwIn({"signal", "constant", "variable", "file"})) next();
      Port p;
      p.off = cur().off;
      std::vector<std::string_view> names{ident()};
      while (acceptD(",")) names.push_back(ident());
      expectD(":");
      p.dir = mode();
      const std::size_t tb = pos_;
      skipBalanced(true);
      p.type = span(tb, pos_);
      range(p, tb, pos_);
      if (acceptD(":=")) {
        const std::size_t db = pos_;
        skipBalanced();
        p.def = span(db, pos_);
      }
      for (const auto n : names) {
        p.name = n;
        out.push_back(p);
      }
      if (!delim(")")) expectD(";");
    }
    expectD(")");
  }
  void endUnit() {
    while (!end() && !kw("end")) next();
    expectKw("end");
    skipBalanced();
    expectD(";");
  }
  void entity() {
    Entity e;
    e.file = file_;
    e.off = cur().off;
    next();
    e.name = ident();
    expectKw("is");
    if (acceptKw("generic")) {
      iface(e.generics);
      expectD(";");
    }
    if (acceptKw("port")) {
      iface(e.ports);
      expectD(";");
    }
    endUnit();
    if (!failed_) ast_.entities.push_back(std::move(e));
  }

  std::string_view src_;
  std::uint32_t file_;
  Ast& ast_;
  std::vector<Token> toks_;
  std::vector<Note> notes_;
  std::size_t pos_ = 0;
  bool failed_ = false;
  Note err_{0, {}};
};

}

std::vector<Note> parse(std::string_view src, std::uint32_t file, Ast& ast) { return Parser(src, file, ast).run(); }

}
