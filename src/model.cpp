#include "model.hpp"
#include <algorithm>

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
    const auto& as = p_.ast.archs;
    d_.binds.resize(p_.ast.instances);
    std::vector<bool> used(p_.ast.entities.size());
    for (std::size_t a = 0; a < as.size(); ++a) {
      for (const Instance* i : instances(static_cast<int>(a))) {
        bind(*i, as[a]);
        const int e = d_.binds[i->id].ent;
        if (e >= 0) used[e] = true;
      }
    }
    sizes();
    for (const int e : d_.byName) {
      if (used[e]) continue;
      (p_.ast.entities[e].ports.empty() ? d_.testbenches : d_.proposed).push_back(e);
    }
    std::stable_sort(d_.proposed.begin(), d_.proposed.end(), [&](int a, int b) { return d_.subtree[a] > d_.subtree[b]; });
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
    std::stable_sort(d_.byName.begin(), d_.byName.end(), [&](int a, int b) { return ci_less(es[a].name, es[b].name); });
    std::vector<int> unique;
    for (const int e : d_.byName) {
      if (!unique.empty() && ci_equal(es[unique.back()].name, es[e].name)) {
        warn(es[e].file, es[e].off, "entidad " + std::string(es[e].name) + " duplicada: se usa esta");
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
        warn(as[a].file, as[a].off, "arquitectura " + std::string(as[a].name) + " de una entidad desconocida");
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
      if (!b.comp) warn(in.file, i.off, std::string(i.target) + " no tiene fuente ni declaración component");
      const auto ip = std::find_if(p_.ips.begin(), p_.ips.end(), [&](const Ip& x) { return ci_equal(x.name, i.target); });
      b.ip = ip != p_.ips.end() ? &*ip : nullptr;
      return;
    }
    const auto& as = d_.archs[b.ent];
    b.arch = d_.defaultArch(b.ent);
    const auto named = std::find_if(as.begin(), as.end(), [&](int a) { return ci_equal(p_.ast.archs[a].name, i.arch); });
    if (named != as.end()) {
      b.arch = *named;
    } else if (!i.arch.empty() || as.size() > 1) {
      warn(in.file, i.off, std::string(i.target) + ": se usa la última arquitectura analizada");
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
      if (cycle) warn(p_.ast.archs[a].file, i->off, "instanciación cíclica de " + std::string(i->target));
      n += 1 + (c >= 0 && !cycle ? size(c) : 0);
    }
    visiting_[a] = false;
    archSize_[a] = n;
    return n;
  }

  const Project& p_;
  Design d_;
  std::vector<int> archSize_;
  std::vector<bool> visiting_;
};

}

Design elaborate(const Project& p) { return Elab(p).run(); }

}
