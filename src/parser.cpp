#include "parser.hpp"
#include "sort.hpp"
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
      } else if (kw("architecture")) {
        architecture();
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
  [[nodiscard]] bool kwAtIn(std::size_t i, std::initializer_list<std::string_view> ks) const {
    return std::any_of(ks.begin(), ks.end(), [&](std::string_view k) { return kwAt(i, k); });
  }
  [[nodiscard]] bool kwIn(std::initializer_list<std::string_view> ks) const { return kwAtIn(pos_, ks); }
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
  enum class Stop : std::uint8_t { Semi, Assign, Comma, Arrow, SemiIs };
  [[nodiscard]] bool stopAt(Stop s) const {
    return delim(";") || (s == Stop::Assign && delim(":=")) || (s == Stop::SemiIs && kw("is")) ||
           (s >= Stop::Comma && s <= Stop::Arrow && delim(",")) || (s == Stop::Arrow && delim("=>"));
  }
  void skipBalanced(Stop stop = Stop::Semi) {
    int depth = 0;
    while (!end() && !(depth == 0 && stopAt(stop))) {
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
      if (kw("constant")) {
        sigDecl(ast_.consts);
      } else if (!acceptKw("end")) {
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
      skipBalanced(Stop::Assign);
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
  void component(std::vector<Component>& out) {
    Component c;
    c.off = cur().off;
    next();
    c.name = ident();
    acceptKw("is");
    if (acceptKw("generic")) {
      iface(c.generics);
      expectD(";");
    }
    if (acceptKw("port")) {
      iface(c.ports);
      expectD(";");
    }
    expectKw("end");
    expectKw("component");
    skipStmt();
    out.push_back(std::move(c));
  }
  void subprogram() {
    skipBalanced(Stop::SemiIs);
    if (acceptD(";")) return;
    next();
    if (kw("new")) {
      skipStmt();
      return;
    }
    while (!end() && !kw("begin")) {
      if (kwIn({"function", "procedure", "impure", "pure"})) {
        subprogram();
      } else {
        skipStmt();
      }
    }
    next();
    while (!end() && !(kw("end") && !kwAtIn(pos_ + 1, {"if", "loop", "case"}))) next();
    skipStmt();
  }
  void sigDecl(std::vector<Port>& out) {
    next();
    std::vector<std::string_view> names{ident()};
    while (acceptD(",")) names.push_back(ident());
    Port p;
    if (acceptD(":")) {
      const std::size_t tb = pos_;
      skipBalanced(Stop::Assign);
      p.type = span(tb, pos_);
      range(p, tb, pos_);
      if (acceptD(":=")) {
        const std::size_t db = pos_;
        skipBalanced();
        p.def = span(db, pos_);
      }
    }
    for (const auto n : names) {
      p.name = n;
      out.push_back(p);
    }
    skipStmt();
  }
  void aliasDecl() {
    next();
    const std::string_view name = ident();
    while (!end() && !kw("is") && !delim(";")) next();
    if (acceptKw("is") && cur().kind == Tok::Id) arch_->aliases.emplace_back(name, cur().text);
    skipStmt();
  }
  [[nodiscard]] std::string_view sig(std::string_view n) const {
    for (const auto& [a, t] : arch_->aliases)
      if (ci_equal(a, n)) return t;
    return n;
  }
  void assocs(std::vector<Assoc>& out) {
    expectD("(");
    while (!end() && !delim(")")) {
      const std::size_t b = pos_;
      skipBalanced(Stop::Arrow);
      Assoc a;
      a.actual = span(b, pos_);
      if (acceptD("=>")) {
        a.formal = a.actual;
        const std::size_t c = pos_;
        skipBalanced(Stop::Comma);
        a.actual = span(c, pos_);
      }
      out.push_back(a);
      if (!acceptD(",")) break;
    }
    expectD(")");
  }
  void instance(Stmt& s, std::vector<Stmt>& out) {
    if (acceptKw("generic")) {
      expectKw("map");
      assocs(s.inst.generics);
    }
    if (acceptKw("port")) {
      expectKw("map");
      assocs(s.inst.ports);
    }
    expectD(";");
    s.inst.id = ast_.instances++;
    out.push_back(std::move(s));
  }
  [[nodiscard]] bool target() const {
    if (cur().kind != Tok::Id ||
        kwIn({"if", "elsif", "case", "when", "for", "while", "loop", "wait", "return", "null", "exit", "next", "report", "assert", "with"}))
      return false;
    std::size_t i = pos_ + 1;
    while (toks_[i].text == "(" || (toks_[i].text == "." && toks_[i + 1].kind == Tok::Id)) {
      if (toks_[i].text == ".") {
        i += 2;
        continue;
      }
      int depth = 0;
      do {
        depth += static_cast<int>(toks_[i].text == "(") - static_cast<int>(toks_[i].text == ")");
        ++i;
      } while (depth > 0 && toks_[i].kind != Tok::End);
    }
    return toks_[i].kind == Tok::Delim && toks_[i].text == "<=";
  }
  void readId(Logic& l) {
    if (cur().kind == Tok::Id) l.reads.push_back(sig(cur().text));
    next();
  }
  void process(Logic& l) {
    l.kind = LogicKind::Process;
    next();
    if (acceptD("(")) {
      while (!end() && !delim(")")) readId(l);
      next();
    }
    while (!end() && !kw("begin")) next();
    const std::size_t from = pos_ + 1;
    bool start = true;
    while (!end() && !(kw("end") && kwAtIn(pos_ + 1, {"process", "postponed"}))) {
      if (kw("case") && toks_[pos_ + 1].kind == Tok::Id && kwAtIn(pos_ + 2, {"is"})) l.cases.push_back(sig(toks_[pos_ + 1].text));
      if (start && cur().kind == Tok::Id && toks_[pos_ + 1].text == ":") {
        next();
        next();
        continue;
      }
      if (start && target()) {
        l.writes.push_back(sig(cur().text));
        next();
        start = false;
        continue;
      }
      start = delim(";") || delim("=>") || kwIn({"begin", "then", "else", "loop", "is"});
      readId(l);
    }
    l.body = span(from, pos_);
    skipStmt();
  }
  void typeDecl(std::vector<Enum>& out) {
    next();
    if (cur().kind == Tok::Id && kwAtIn(pos_ + 1, {"is"}) && toks_[pos_ + 2].text == "(") {
      Enum e{cur().text, {}};
      next();
      next();
      next();
      while (cur().kind == Tok::Id && toks_[pos_ + 1].text == ",") {
        e.lits.push_back(cur().text);
        next();
        next();
      }
      if (cur().kind == Tok::Id && toks_[pos_ + 1].text == ")") {
        e.lits.push_back(cur().text);
        out.push_back(std::move(e));
      }
    }
    skipStmt();
  }
  void concurrent(Logic& l) {
    l.kind = LogicKind::Assign;
    const bool sel = acceptKw("with");
    while (sel && !end() && !kw("select") && !delim(";")) readId(l);
    if (sel) {
      acceptKw("select");
      acceptD("?");
    }
    if (cur().kind == Tok::Id) {
      l.writes.push_back(sig(cur().text));
      next();
    }
    while (!end() && !delim(";")) readId(l);
    next();
  }
  void logic(std::vector<Logic>& out, std::string_view label, std::uint32_t off) {
    Logic l;
    l.label = label;
    l.off = off;
    if (kw("process")) {
      process(l);
    } else {
      concurrent(l);
    }
    out.push_back(std::move(l));
  }
  void stmt(std::vector<Stmt>& out, std::vector<Logic>& lg) {
    if (cur().kind != Tok::Id || toks_[pos_ + 1].text != ":") {
      const std::uint32_t off = cur().off;
      acceptKw("postponed");
      if (kwIn({"process", "with"}) || target()) {
        logic(lg, {}, off);
      } else if (kw("component")) {
        component(arch_->comps);
      } else if (kw("signal")) {
        sigDecl(arch_->sigs);
      } else if (kw("alias")) {
        aliasDecl();
      } else if (kw("begin")) {
        next();
      } else {
        skipStmt();
      }
      return;
    }
    Stmt s;
    s.inst.label = cur().text;
    s.inst.off = cur().off;
    next();
    next();
    acceptKw("postponed");
    if (acceptKw("entity")) {
      const std::string_view first = ident();
      s.inst.target = first;
      if (acceptD(".")) {
        s.inst.lib = first;
        s.inst.target = ident();
      }
      if (acceptD("(")) {
        s.inst.arch = ident();
        expectD(")");
      }
      instance(s, out);
    } else if (kwIn({"process", "with"}) || target()) {
      logic(lg, s.inst.label, s.inst.off);
    } else if (kwIn({"for", "if"})) {
      generate(s, out);
    } else if (kw("block")) {
      block(s, out);
    } else if (kw("case")) {
      caseGenerate(s, out);
    } else if (acceptKw("component") ||
               (cur().kind == Tok::Id && (kwAtIn(pos_ + 1, {"port", "generic"}) || toks_[pos_ + 1].text == ";"))) {
      s.inst.viaComponent = true;
      s.inst.target = ident();
      instance(s, out);
    } else {
      skipStmt();
    }
  }
  void block(Stmt& s, std::vector<Stmt>& out) {
    s.gen = GenKind::Block;
    next();
    if (acceptD("(")) {
      skipBalanced();
      expectD(")");
    }
    acceptKw("is");
    stmts(s.body, s.logic);
    expectKw("end");
    expectKw("block");
    skipStmt();
    out.push_back(std::move(s));
  }
  void caseGenerate(const Stmt& s, std::vector<Stmt>& out) {
    while (!end() && !kw("generate")) next();
    expectKw("generate");
    while (kw("when")) {
      Stmt alt;
      alt.gen = GenKind::Case;
      alt.inst.label = s.inst.label;
      alt.inst.off = cur().off;
      next();
      const std::size_t b = pos_;
      while (!end() && !delim("=>")) next();
      alt.header = span(b, pos_);
      expectD("=>");
      stmts(alt.body, alt.logic);
      if (kw("end") && !kwAt(pos_ + 1, "generate")) skipStmt();
      out.push_back(std::move(alt));
    }
    expectKw("end");
    expectKw("generate");
    skipStmt();
  }
  void alternative(Stmt& s, std::size_t b) {
    while (!end() && !kw("generate")) next();
    s.header = span(b, pos_);
    expectKw("generate");
    stmts(s.body, s.logic);
  }
  void generate(Stmt& s, std::vector<Stmt>& out) {
    const std::string_view label = s.inst.label;
    s.gen = kw("for") ? GenKind::For : GenKind::If;
    next();
    alternative(s, pos_);
    out.push_back(std::move(s));
    while (kwIn({"elsif", "else"})) {
      Stmt alt;
      alt.gen = GenKind::If;
      alt.inst.label = label;
      alt.inst.off = cur().off;
      const bool els = kw("else");
      next();
      alternative(alt, els ? pos_ - 1 : pos_);
      out.push_back(std::move(alt));
    }
    expectKw("end");
    expectKw("generate");
    skipStmt();
  }
  void stmts(std::vector<Stmt>& out, std::vector<Logic>& lg) {
    while (!end() && !kwIn({"end", "elsif", "else", "when"})) stmt(out, lg);
  }
  void architecture() {
    Arch a;
    arch_ = &a;
    a.file = file_;
    a.off = cur().off;
    next();
    a.name = ident();
    expectKw("of");
    a.entity = ident();
    expectKw("is");
    while (!end() && !kw("begin")) {
      if (kw("component")) {
        component(a.comps);
      } else if (kw("signal")) {
        sigDecl(a.sigs);
      } else if (kw("constant")) {
        sigDecl(a.consts);
      } else if (kw("alias")) {
        aliasDecl();
      } else if (kwIn({"function", "procedure", "impure", "pure"})) {
        subprogram();
      } else if (kw("type")) {
        typeDecl(a.enums);
      } else {
        skipStmt();
      }
    }
    expectKw("begin");
    stmts(a.body, a.logic);
    endUnit();
    stableSort(a.sigs, [](const Port& x, const Port& y) { return ci_less(x.name, y.name); });
    if (!failed_) ast_.archs.push_back(std::move(a));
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
    while (!end() && !kwIn({"end", "begin"})) {
      if (kw("type")) {
        typeDecl(e.enums);
      } else {
        skipStmt();
      }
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
  Arch* arch_ = nullptr;
  Note err_{0, {}};
};

}

std::vector<Note> parse(std::string_view src, std::uint32_t file, Ast& ast) { return Parser(src, file, ast).run(); }

}
