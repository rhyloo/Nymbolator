#include "fsm.hpp"
#include "lexer.hpp"
#include "text.hpp"
#include <algorithm>

namespace vv {

namespace {

constexpr std::string_view otherwise = "otro caso";
constexpr std::string_view joint = " · ";

void allLogic(const std::vector<Logic>& lg, const std::vector<Stmt>& body, std::vector<const Logic*>& out) {
  for (const auto& l : lg) out.push_back(&l);
  for (const auto& s : body) allLogic(s.logic, s.body, out);
}

const Port* sigOf(const Arch& a, std::string_view n) {
  const auto it = std::find_if(a.sigs.begin(), a.sigs.end(), [&](const Port& p) { return ci_equal(p.name, n); });
  return it == a.sigs.end() ? nullptr : &*it;
}

const Port* selector(const Arch& a, const std::vector<const Logic*>& lg, std::string_view type) {
  for (const Logic* l : lg) {
    for (const auto c : l->cases) {
      const Port* p = sigOf(a, c);
      if (p && ci_equal(p->type, type)) return p;
    }
  }
  return nullptr;
}

std::string_view literal(const Fsm& m, std::string_view t) {
  const auto it = std::find_if(m.states.begin(), m.states.end(), [&](std::string_view s) { return ci_equal(s, t); });
  return it == m.states.end() ? std::string_view{} : *it;
}

std::string squash(std::string_view s) {
  std::string r;
  for (const char c : s) {
    if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
      r += c;
    } else if (r.back() != ' ') {
      r += ' ';
    }
  }
  return r;
}

class Walk {
public:
  Walk(const Arch& a, std::vector<Fsm>& ms, std::string_view body) : a_(a), ms_(ms), body_(body) {
    std::vector<LexError> errs;
    toks_ = lex(body, errs);
  }

  void run() {
    while (at(i_).kind != Tok::End) step();
  }

private:
  struct Frame {
    int fsm;
    std::string sel;
    std::vector<std::string_view> choices;
    std::size_t depth;
  };

  [[nodiscard]] const Token& at(std::size_t i) const { return toks_[std::min(i, toks_.size() - 1)]; }
  [[nodiscard]] bool is(std::size_t i, std::string_view k) const { return ci_equal(at(i).text, k); }
  [[nodiscard]] std::size_t until(std::size_t i, std::string_view stop) const {
    while (at(i).kind != Tok::End && !is(i, stop) && !is(i, ";")) ++i;
    return i;
  }
  [[nodiscard]] std::string text(std::size_t b, std::size_t e) const {
    if (b >= e) return {};
    return squash(body_.substr(at(b).off, at(e - 1).off + at(e - 1).text.size() - at(b).off));
  }
  [[nodiscard]] int machineOf(std::string_view sig) const {
    const Port* p = sigOf(a_, sig);
    for (std::size_t m = 0; p && m < ms_.size(); ++m)
      if (ci_equal(ms_[m].type, p->type)) return static_cast<int>(m);
    return -1;
  }

  void step() {
    const std::size_t i = i_;
    if (is(i, "end")) {
      if (is(i + 1, "if") && !conds_.empty()) conds_.pop_back();
      if (is(i + 1, "case") && !frames_.empty()) frames_.pop_back();
      i_ = i + 2;
    } else if (is(i, "if") || is(i, "elsif")) {
      const std::size_t e = until(i + 1, "then");
      std::string c = text(i + 1, e);
      if (is(i, "if")) {
        conds_.push_back(std::move(c));
      } else if (!conds_.empty()) {
        conds_.back() = std::move(c);
      }
      i_ = e + 1;
    } else if (is(i, "else")) {
      if (!conds_.empty()) conds_.back() = otherwise;
      ++i_;
    } else if (is(i, "case")) {
      const std::size_t e = until(i + 1, "is");
      frames_.push_back({machineOf(at(i + 1).text), text(i + 1, e), {}, conds_.size()});
      i_ = e + 1;
    } else if (is(i, "when") && !frames_.empty()) {
      const std::size_t e = until(i + 1, "=>");
      if (is(e, "=>")) {
        Frame& f = frames_.back();
        f.choices.clear();
        for (std::size_t k = i + 1; k < e; ++k)
          if (!is(k, "|")) f.choices.push_back(at(k).text);
        conds_.resize(f.depth);
        if (f.fsm < 0) conds_.push_back(f.sel + " = " + text(i + 1, e));
      }
      i_ = e + 1;
    } else {
      if (at(i).kind == Tok::Id && is(i + 1, "<=") && is(i + 3, ";")) assign(i);
      ++i_;
    }
  }

  void assign(std::size_t i) {
    const int m = machineOf(at(i).text);
    if (m < 0) return;
    Fsm& f = ms_[m];
    const std::string_view to = literal(f, at(i + 2).text);
    if (to.empty()) return;
    const auto fr = std::find_if(frames_.rbegin(), frames_.rend(), [&](const Frame& x) { return x.fsm == m; });
    if (fr == frames_.rend()) {
      if (f.init.empty()) f.init = to;
      return;
    }
    std::string cond;
    for (std::size_t k = fr->depth; k < conds_.size(); ++k) cond += (cond.empty() ? std::string() : std::string(joint)) + conds_[k];
    for (const auto c : fr->choices) {
      const std::string_view from = literal(f, c);
      f.trans.push_back({from.empty() ? c : from, to, cond});
    }
  }

  const Arch& a_;
  std::vector<Fsm>& ms_;
  std::string_view body_;
  std::vector<Token> toks_;
  std::size_t i_ = 0;
  std::vector<std::string> conds_;
  std::vector<Frame> frames_;
};

}

std::vector<const Enum*> enumsOf(const Arch& a, const Entity& en) {
  std::vector<const Enum*> v;
  for (const auto* list : {&a.enums, &en.enums})
    for (const auto& e : *list) v.push_back(&e);
  return v;
}

std::vector<std::string_view> stateTypes(const Arch& a, const Entity& en) {
  std::vector<const Logic*> lg;
  allLogic(a.logic, a.body, lg);
  std::vector<std::string_view> out;
  for (const Enum* e : enumsOf(a, en))
    if (selector(a, lg, e->name)) out.push_back(e->name);
  return out;
}

std::vector<Fsm> machines(const Arch& a, const Entity& en) {
  std::vector<const Logic*> lg;
  allLogic(a.logic, a.body, lg);
  std::vector<Fsm> ms;
  std::vector<std::string_view> defs;
  for (const Enum* ep : enumsOf(a, en)) {
    const Enum& e = *ep;
    const Port* p = selector(a, lg, e.name);
    if (!p) continue;
    ms.push_back({p->name, e.name, {}, e.lits, {}});
    defs.push_back(p->def);
  }
  for (const Logic* l : lg) Walk(a, ms, l->body).run();
  for (std::size_t m = 0; m < ms.size(); ++m)
    if (ms[m].init.empty()) ms[m].init = literal(ms[m], defs[m]);
  return ms;
}

}
