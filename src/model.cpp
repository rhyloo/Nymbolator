#include "model.hpp"
#include "sort.hpp"
#include <algorithm>
#include <map>

namespace vv {

void collect(const std::vector<Stmt>& body, std::vector<const Instance*>& out) {
  for (const auto& s : body) {
    if (s.gen == GenKind::None) out.push_back(&s.inst);
    collect(s.body, out);
  }
}

int Design::find(std::string_view name) const {
  const auto& es = p->ast.entities;
  const auto it = std::lower_bound(byName.begin(), byName.end(), name,
                                   [&](int e, std::string_view n) { return ci_less(es[e].name, n); });
  return it != byName.end() && ci_equal(es[*it].name, name) ? *it : -1;
}

namespace {

class Elab {
public:
  explicit Elab(const Project& p) : p_(p) { d_.p = &p; }

  Design run() {
    index();
    for (const auto& c : p_.ast.consts)
      if (const auto v = eval(c.def, d_.consts)) d_.consts.emplace_back(c.name, *v);
    const auto& as = p_.ast.archs;
    d_.binds.resize(p_.ast.instances);
    warned_.assign(p_.ast.entities.size(), false);
    std::vector<bool> used(p_.ast.entities.size());
    std::vector<bool> benched(p_.ast.entities.size());
    for (std::size_t a = 0; a < as.size(); ++a) {
      const int owner = d_.find(as[a].entity);
      const bool bench = owner >= 0 && p_.ast.entities[owner].ports.empty();
      for (const Instance* i : instances(static_cast<int>(a))) {
        bind(*i, as[a]);
        const int e = d_.binds[i->id].ent;
        if (e >= 0) (bench ? benched : used)[e] = true;
      }
    }
    sizes();
    std::vector<int> duts;
    for (const int e : d_.byName) {
      if (used[e]) continue;
      const bool bench = p_.ast.entities[e].ports.empty();
      if (!bench && benched[e]) {
        duts.push_back(e);
        continue;
      }
      (bench ? d_.testbenches : d_.proposed).push_back(e);
    }
    if (d_.proposed.empty()) d_.proposed = std::move(duts);
    stableSort(d_.proposed, [&](int a, int b) { return d_.subtree[a] > d_.subtree[b]; });
    const auto& pool = d_.proposed.empty() ? d_.testbenches : d_.proposed;
    for (const int e : pool)
      if (d_.subtree[e] == d_.subtree[pool.front()]) d_.tied.push_back(e);
    if (d_.tied.size() == 1) {
      d_.top = d_.tied.front();
      d_.tied.clear();
    }
    return std::move(d_);
  }

private:
  void warn(std::uint32_t file, std::uint32_t off, const std::string& msg) { d_.diags.push_back(p_.where(file, off) + ": " + msg); }

  void index() {
    const auto& es = p_.ast.entities;
    for (int e = 0; e < static_cast<int>(es.size()); ++e) d_.byName.push_back(e);
    stableSort(d_.byName, [&](int a, int b) { return ci_less(es[a].name, es[b].name); });
    std::vector<int> unique;
    for (const int e : d_.byName) {
      if (!unique.empty() && ci_equal(es[unique.back()].name, es[e].name)) {
        warn(es[e].file, es[e].off, "duplicate entity " + std::string(es[e].name) + ": using this one");
        unique.back() = e;
      } else {
        unique.push_back(e);
      }
    }
    d_.byName = std::move(unique);
    d_.archs.resize(es.size());
    const auto& as = p_.ast.archs;
    for (int a = 0; a < static_cast<int>(as.size()); ++a) {
      const int e = d_.find(as[a].entity);
      if (e < 0) {
        warn(as[a].file, as[a].off, "architecture " + std::string(as[a].name) + " of an unknown entity");
      } else {
        d_.archs[e].push_back(a);
      }
    }
  }

  [[nodiscard]] std::vector<const Instance*> instances(int a) const {
    std::vector<const Instance*> v;
    collect(p_.ast.archs[a].body, v);
    return v;
  }

  void bind(const Instance& i, const Arch& in) {
    Bind& b = d_.binds[i.id];
    b.ent = d_.find(i.target);
    if (b.ent < 0) {
      const auto c = std::find_if(in.comps.begin(), in.comps.end(), [&](const Component& x) { return ci_equal(x.name, i.target); });
      b.comp = c != in.comps.end() ? &*c : nullptr;
      if (!b.comp) warn(in.file, i.off, std::string(i.target) + " has no source and no component declaration");
      const auto ip = std::find_if(p_.ips.begin(), p_.ips.end(), [&](const Ip& x) { return ci_equal(x.name, i.target); });
      b.ip = ip != p_.ips.end() ? &*ip : nullptr;
      return;
    }
    const auto& as = d_.archs[b.ent];
    b.arch = d_.defaultArch(b.ent);
    const auto named = std::find_if(as.begin(), as.end(), [&](int a) { return ci_equal(p_.ast.archs[a].name, i.arch); });
    if (named != as.end()) {
      b.arch = *named;
    } else if (!i.arch.empty() || (as.size() > 1 && !warned_[b.ent])) {
      if (i.arch.empty()) warned_[b.ent] = true;
      warn(in.file, i.off, std::string(i.target) + ": using the last analysed architecture");
    }
  }

  void sizes() {
    const auto& as = p_.ast.archs;
    archSize_.assign(as.size(), -1);
    visiting_.assign(as.size(), false);
    d_.subtree.assign(p_.ast.entities.size(), 0);
    for (std::size_t e = 0; e < d_.subtree.size(); ++e) {
      const int a = d_.defaultArch(static_cast<int>(e));
      if (a >= 0) d_.subtree[e] = size(a);
    }
  }

  int size(int a) {
    if (archSize_[a] >= 0) return archSize_[a];
    visiting_[a] = true;
    int n = 0;
    for (const Instance* i : instances(a)) {
      const int c = d_.binds[i->id].arch;
      const bool cycle = c >= 0 && visiting_[c];
      if (cycle) warn(p_.ast.archs[a].file, i->off, "cyclic instantiation of " + std::string(i->target));
      n += 1 + (c >= 0 && !cycle ? size(c) : 0);
    }
    visiting_[a] = false;
    archSize_[a] = n;
    return n;
  }

  const Project& p_;
  Design d_;
  std::vector<int> archSize_;
  std::vector<bool> visiting_, warned_;
};

}

Design elaborate(const Project& p) { return Elab(p).run(); }

namespace {

bool idChar(char c) {
  const char l = lower(c);
  return (l >= 'a' && l <= 'z') || (l >= '0' && l <= '9') || c == '_';
}

std::string trimmed(std::string_view s) {
  const auto b = s.find_first_not_of(" \t\r\n");
  if (b == std::string_view::npos) return {};
  return std::string(s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1));
}

}

std::string bracket(std::string_view r, const Env& env) {
  const auto val = [&](std::string_view x) {
    std::string t = trimmed(x);
    const auto v = eval(t, env);
    return v ? std::to_string(*v) : t;
  };
  int depth = 0;
  std::size_t i = 0;
  while (i < r.size()) {
    if (!idChar(r[i])) {
      depth += static_cast<int>(r[i] == '(') - static_cast<int>(r[i] == ')');
      ++i;
      continue;
    }
    std::size_t j = i;
    while (j < r.size() && idChar(r[j])) ++j;
    const auto w = r.substr(i, j - i);
    if (depth == 0 && (ci_equal(w, "downto") || ci_equal(w, "to"))) return "[" + val(r.substr(0, i)) + ":" + val(r.substr(j)) + "]";
    i = j;
  }
  return "[" + val(r) + "]";
}

std::string slice(std::string_view actual) {
  const auto o = actual.find('(');
  return trimmed(actual.substr(0, o)) + bracket(actual.substr(o + 1, actual.rfind(')') - o - 1));
}

Pin pinOf(const Port& p, const Env& env) { return {p.name, p.dir, p.bus, p.bus ? bracket(p.range, env) : std::string()}; }

namespace {

Env genericEnv(const Env& pkg, const std::vector<Port>& gens, const Instance* inst, const Env& outer) {
  Env env = pkg;
  std::size_t n = 0;
  for (std::size_t k = 0; k < gens.size(); ++k) {
    const Port& g = gens[k];
    const Assoc* a = nullptr;
    for (std::size_t j = 0; inst && !a && j < inst->generics.size(); ++j) {
      const Assoc& as = inst->generics[j];
      if (as.formal.empty() ? j == k : ci_equal(as.formal, g.name)) a = &as;
    }
    const auto v = a ? eval(a->actual, outer) : eval(g.def, env);
    if (v) env.emplace(env.begin() + static_cast<std::ptrdiff_t>(n++), g.name, *v);
  }
  return env;
}

}

Bind Design::root(int ent) const { return {ent, defaultArch(ent), nullptr, nullptr, genericEnv(consts, p->ast.entities[ent].generics, nullptr, {})}; }

AssocKind classify(std::string_view a, const std::vector<std::string_view>& visible, std::string_view& net) {
  if (ci_equal(a, "open")) return AssocKind::Open;
  const auto id = a.substr(0, static_cast<std::size_t>(std::find_if(a.begin(), a.end(), [](char c) {
                                                       const char l = lower(c);
                                                       return !((l >= 'a' && l <= 'z') || (l >= '0' && l <= '9') || c == '_');
                                                     }) - a.begin()));
  const auto rest = a.substr(std::min(a.find_first_not_of(' ', id.size()), a.size()));
  if (id.empty() || !std::binary_search(visible.begin(), visible.end(), id, ci_less)) return AssocKind::Expr;
  net = id;
  if (rest.empty()) return AssocKind::Resolved;
  return rest.front() == '(' && rest.back() == ')' ? AssocKind::Partial : AssocKind::Expr;
}

namespace {

class LevelBuilder {
public:
  LevelBuilder(const Design& d, const Bind& b) : d_(d), p_(*d.p), env_(b.env) {
    l_.ent = b.ent;
    l_.arch = b.arch;
    const int arch = b.arch;
    for (const auto& port : p_.ast.entities[b.ent].ports) {
      l_.ports.push_back(pinOf(port, env_));
      visible_.push_back(port.name);
    }
    if (arch < 0) return;
    const Arch& a = p_.ast.archs[arch];
    for (const auto& c : a.consts)
      if (const auto v = eval(c.def, env_)) env_.emplace(env_.begin(), c.name, *v);
    sigs_ = &a.sigs;
    for (const auto& sg : a.sigs) visible_.push_back(sg.name);
    stableSort(visible_, ci_less);
    walk(a.body, -1);
    gather(a.logic, a.body, -1);
    logic();
    for (std::size_t i = 0; i < l_.ports.size(); ++i) {
      const auto it = netIndex(l_.ports[i].name, false);
      if (it >= 0) l_.nets[it].ends.push_back({-1, static_cast<int>(i), AssocKind::Resolved, l_.ports[i].name});
    }
  }
  Level take() { return std::move(l_); }

private:
  int netIndex(std::string_view name, bool create) {
    const auto it = std::find_if(l_.nets.begin(), l_.nets.end(), [&](const Net& n) { return !n.name.empty() && ci_equal(n.name, name); });
    if (it != l_.nets.end()) return static_cast<int>(it - l_.nets.begin());
    if (!create) return -1;
    l_.nets.push_back({name, {}});
    return static_cast<int>(l_.nets.size()) - 1;
  }

  void walk(const std::vector<Stmt>& body, int parent) {
    for (const auto& s : body) {
      Block b;
      b.parent = parent;
      b.inst = &s.inst;
      if (s.gen != GenKind::None) {
        b.kind = BlockKind::Group;
        const bool els = s.gen == GenKind::If && s.header == "else";
        const char* pre = s.gen == GenKind::For     ? ": for "
                          : s.gen == GenKind::Case  ? ": when "
                          : s.gen == GenKind::Block ? ": block"
                          : els                     ? ": "
                                                    : ": if ";
        b.label = std::string(s.inst.label) + pre + std::string(s.header);
        l_.blocks.push_back(std::move(b));
        groupOf_[&s] = static_cast<int>(l_.blocks.size()) - 1;
        walk(s.body, static_cast<int>(l_.blocks.size()) - 1);
        continue;
      }
      instance(s.inst, b);
    }
  }

  void instance(const Instance& i, Block& b) {
    b.bind = d_.binds[i.id];
    const auto& es = p_.ast.entities;
    const std::vector<Port>* ports = b.bind.ent >= 0 ? &es[b.bind.ent].ports : b.bind.comp ? &b.bind.comp->ports : nullptr;
    const std::vector<Port> none;
    b.bind.env = genericEnv(d_.consts, b.bind.ent >= 0 ? es[b.bind.ent].generics : b.bind.comp ? b.bind.comp->generics : none, &i, env_);
    b.kind = b.bind.ent >= 0 ? BlockKind::Inst : BlockKind::BlackBox;
    b.label = std::string(i.label) + " : " + std::string(b.bind.ent >= 0 ? es[b.bind.ent].name : i.target);
    if (ports) {
      for (const auto& port : *ports) b.pins.push_back(pinOf(port, b.bind.env));
    }
    const int bi = static_cast<int>(l_.blocks.size());
    for (std::size_t k = 0; k < i.ports.size(); ++k) {
      const Assoc& a = i.ports[k];
      const auto base = a.formal.substr(0, a.formal.find_first_of(" ("));
      int pin = -1;
      if (a.formal.empty()) {
        pin = k < b.pins.size() ? static_cast<int>(k) : -1;
      } else {
        const auto it = std::find_if(b.pins.begin(), b.pins.end(), [&](const Pin& x) { return ci_equal(x.name, base); });
        pin = it != b.pins.end() ? static_cast<int>(it - b.pins.begin()) : -1;
      }
      if (pin < 0) {
        if (ports) l_.diags.push_back(p_.where(p_.ast.archs[l_.arch].file, i.off) + ": " + std::string(i.label) + ": association without port " + std::string(a.formal));
        b.pins.push_back({base, Dir::Unknown, false, {}});
        pin = static_cast<int>(b.pins.size()) - 1;
      }
      std::string_view net;
      const AssocKind kind = classify(a.actual, visible_, net);
      const int n = kind == AssocKind::Resolved || kind == AssocKind::Partial ? netIndex(net, true) : -1;
      const End e{bi, pin, kind, a.actual};
      if (kind == AssocKind::Expr) words(a.actual, exprUse_);
      if (n >= 0) {
        l_.nets[n].ends.push_back(e);
      } else {
        l_.nets.push_back({{}, {e}});
      }
    }
    l_.blocks.push_back(std::move(b));
  }

  struct Pending {
    const Logic* l;
    int parent;
    std::vector<std::string_view> in, out;
  };

  void gather(const std::vector<Logic>& lg, const std::vector<Stmt>& body, int parent) {
    for (const auto& l : lg) pending_.push_back({&l, parent, {}, {}});
    for (const auto& s : body)
      if (s.gen != GenKind::None) gather(s.logic, s.body, groupOf_.at(&s));
  }

  [[nodiscard]] std::vector<std::string_view> visibleOf(const std::vector<std::string_view>& names) const {
    std::vector<std::string_view> v;
    for (const auto n : names) {
      if (!std::binary_search(visible_.begin(), visible_.end(), n, ci_less)) continue;
      if (std::none_of(v.begin(), v.end(), [&](std::string_view x) { return ci_equal(x, n); })) v.push_back(n);
    }
    return v;
  }

  void logic() {
    const auto types = stateTypes(p_.ast.archs[l_.arch], p_.ast.entities[l_.ent]);
    const auto state = [&](std::string_view n) {
      const auto it = std::find_if(sigs_->begin(), sigs_->end(), [&](const Port& x) { return ci_equal(x.name, n); });
      return it != sigs_->end() && std::any_of(types.begin(), types.end(), [&](std::string_view t) { return ci_equal(t, it->type); });
    };
    std::map<std::string, int> use;
    for (auto& p : pending_) {
      p.out = visibleOf(p.l->writes);
      for (const auto n : visibleOf(p.l->reads))
        if (std::none_of(p.out.begin(), p.out.end(), [&](std::string_view x) { return ci_equal(x, n); })) p.in.push_back(n);
      for (const auto n : p.in) ++use[low(n)];
      for (const auto n : p.out) ++use[low(n)];
    }
    for (const auto& n : l_.nets) use[low(n.name)] += static_cast<int>(n.ends.size());
    for (const auto& port : l_.ports) ++use[low(port.name)];
    for (const auto w : visibleOf(exprUse_)) ++use[low(w)];
    for (const auto& p : pending_) {
      Block b;
      b.kind = BlockKind::Logic;
      b.parent = p.parent;
      b.logic = p.l;
      b.fsm = std::any_of(p.in.begin(), p.in.end(), state) || std::any_of(p.out.begin(), p.out.end(), state);
      b.label = std::string(p.l->label) + " : " + (p.l->kind == LogicKind::Process ? "process" : "<=");
      const int bi = static_cast<int>(l_.blocks.size());
      for (const auto* side : {&p.in, &p.out}) {
        for (const auto n : *side) {
          if (use[low(n)] < 2) continue;
          const auto port = std::find_if(l_.ports.begin(), l_.ports.end(), [&](const Pin& x) { return ci_equal(x.name, n); });
          const Pin like = port != l_.ports.end() ? *port : pinOf(*std::find_if(sigs_->begin(), sigs_->end(), [&](const Port& x) { return ci_equal(x.name, n); }), env_);
          b.pins.push_back({n, side == &p.in ? Dir::In : Dir::Out, like.bus, like.width});
          l_.nets[netIndex(n, true)].ends.push_back({bi, static_cast<int>(b.pins.size()) - 1, AssocKind::Resolved, n});
        }
      }
      if (!b.pins.empty()) l_.blocks.push_back(std::move(b));
    }
  }

  static void words(std::string_view text, std::vector<std::string_view>& out) {
    std::size_t i = 0;
    while (i < text.size()) {
      std::size_t j = i;
      while (j < text.size() && idChar(text[j])) ++j;
      if (j > i) out.push_back(text.substr(i, j - i));
      i = j + static_cast<std::size_t>(j == i);
    }
  }

  static std::string low(std::string_view v) {
    std::string r(v);
    std::transform(r.begin(), r.end(), r.begin(), lower);
    return r;
  }

  const Design& d_;
  const Project& p_;
  Env env_;
  Level l_;
  std::vector<std::string_view> visible_;
  const std::vector<Port>* sigs_ = nullptr;
  std::map<const Stmt*, int> groupOf_;
  std::vector<Pending> pending_;
  std::vector<std::string_view> exprUse_;
};

}

Level buildLevel(const Design& d, const Bind& b) { return LevelBuilder(d, b).take(); }

Level stateLevel(const Fsm& m, const Level& parent) {
  constexpr std::string_view always = "always";
  Level l;
  l.ent = parent.ent;
  l.arch = parent.arch;
  std::vector<std::string_view> names;
  if (!m.init.empty()) names.push_back(m.init);
  for (const auto s : m.states)
    if (s != m.init) names.push_back(s);
  const auto find = [&](std::string_view n) { return static_cast<int>(std::find_if(names.begin(), names.end(), [&](std::string_view x) { return ci_equal(x, n); }) - names.begin()); };
  for (const auto& t : m.trans)
    if (find(t.from) == static_cast<int>(names.size())) names.push_back(t.from);
  for (const auto n : names) {
    Block b;
    b.kind = BlockKind::Logic;
    b.label = " : " + std::string(n) + (n == m.init ? " (initial)" : "");
    b.pins.push_back({{}, Dir::In, false, {}});
    l.blocks.push_back(std::move(b));
  }
  std::vector<int> into(names.size(), -1);
  for (const auto& t : m.trans) {
    const int f = find(t.from);
    const int d = find(t.to);
    auto& pins = l.blocks[f].pins;
    pins.push_back({t.cond.empty() ? always : std::string_view(t.cond), Dir::Out, false, {}});
    if (into[d] < 0) {
      into[d] = static_cast<int>(l.nets.size());
      l.nets.push_back({names[d], {}});
    }
    l.nets[into[d]].ends.push_back({f, static_cast<int>(pins.size()) - 1, AssocKind::Resolved, names[d]});
  }
  for (std::size_t d = 0; d < names.size(); ++d)
    if (into[d] >= 0) l.nets[into[d]].ends.push_back({static_cast<int>(d), 0, AssocKind::Resolved, names[d]});
  return l;
}

Level fold(const Level& l, const std::vector<bool>& open) {
  Level f = l;
  const std::size_t nb = l.blocks.size();
  std::vector<int> owner(nb, -1);
  for (std::size_t b = 0; b < nb; ++b) {
    const int p = l.blocks[b].parent;
    if (p < 0) continue;
    owner[b] = owner[p] >= 0 ? owner[p] : open[p] ? -1 : p;
    f.blocks[b].hidden = owner[b] >= 0;
  }
  for (std::size_t b = 0; b < nb; ++b) {
    Block& k = f.blocks[b];
    if (k.kind != BlockKind::Group || k.hidden || open[b]) continue;
    k.kind = BlockKind::Inst;
    const auto c = k.label.find(": ");
    k.label = k.label.substr(0, c) + " : " + k.label.substr(c + 2);
  }
  for (auto& n : f.nets) {
    const bool inside = std::all_of(n.ends.begin(), n.ends.end(), [&](const End& e) { return e.block >= 0 && owner[e.block] >= 0 && owner[e.block] == owner[n.ends.front().block]; });
    std::vector<End> ends;
    for (const End& e : n.ends) {
      const int g = e.block < 0 ? -1 : owner[e.block];
      if (g < 0) {
        ends.push_back(e);
        continue;
      }
      if (n.name.empty() || inside) continue;
      const Pin& src = l.blocks[e.block].pins[e.pin];
      const Dir side = src.dir == Dir::In ? Dir::In : src.dir == Dir::Out || src.dir == Dir::Buffer ? Dir::Out : Dir::Inout;
      auto& pins = f.blocks[g].pins;
      const auto it = std::find_if(ends.begin(), ends.end(), [&](const End& x) { return x.block == g; });
      if (it == ends.end()) {
        pins.push_back({n.name, side, src.bus, src.width});
        ends.push_back({g, static_cast<int>(pins.size()) - 1, AssocKind::Resolved, n.name});
      } else if (pins[it->pin].dir != side) {
        pins[it->pin].dir = Dir::Inout;
      }
    }
    n.ends = std::move(ends);
  }
  return f;
}

std::string Block::name() const {
  const auto c = label.find(" : ");
  if (c == std::string::npos) return label;
  return c > 0 ? label.substr(0, c) : label.substr(c + 3);
}

namespace {

void walkNet(const Design& d, const Bind& b, std::string_view net, const std::string& where, std::vector<int>& stack, std::vector<Hop>& out) {
  out.push_back({where, net});
  const Level l = buildLevel(d, b);
  const auto it = std::find_if(l.nets.begin(), l.nets.end(), [&](const Net& n) { return ci_equal(n.name, net); });
  if (it == l.nets.end()) return;
  for (const End& e : it->ends) {
    if (e.block < 0) continue;
    const Block& k = l.blocks[e.block];
    if (!k.enterable() || std::find(stack.begin(), stack.end(), k.bind.arch) != stack.end()) continue;
    stack.push_back(k.bind.arch);
    walkNet(d, k.bind, k.pins[e.pin].name, where + " / " + std::string(k.inst->label), stack, out);
    stack.pop_back();
  }
}

}

std::vector<Hop> trace(const Design& d, const Bind& b, std::string_view net, const std::string& where) {
  std::vector<int> stack{b.arch};
  std::vector<Hop> out;
  walkNet(d, b, net, where, stack, out);
  return out;
}

}
