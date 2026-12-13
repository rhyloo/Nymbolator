#include "layout.hpp"
#include "sort.hpp"
#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <map>
#include <span>

namespace vv {

Side sideOf(Dir d) { return d == Dir::In || d == Dir::Unknown ? Side::Left : Side::Right; }

Side portSide(Dir d) { return d == Dir::In ? Side::Left : d == Dir::Inout ? Side::Bottom : Side::Right; }

std::string pinText(const Pin& p) { return p.width.empty() ? std::string(p.name) : std::string(p.name) + " " + p.width; }

namespace {

using geo::gap;
using geo::lineGap;
using geo::marker;
using geo::pad;

constexpr int grid = 8;
constexpr int halfGrid = grid / 2;
constexpr int pinAir = 6;
constexpr int trackAir = 4;
constexpr int stubLen = 16;
constexpr int jogFirst = 2;
constexpr int midGap = 16;
constexpr int minBox = 60;
constexpr int frameMargin = 20;
constexpr int sweeps = 4;
constexpr std::string_view sep = " : ";
constexpr std::string_view ipMark = "IP";
constexpr std::string_view fsmMark = "FSM";
constexpr std::size_t minGlobal = 3;

int roundTo(int v, int residue) { return v + ((residue - v) % grid + grid) % grid; }

int jogY(int j) { return j == 0 ? 0 : jogFirst + grid * (j - 1); }

std::string_view markOf(const Block& k) { return k.bind.ip ? ipMark : k.fsm ? fsmMark : std::string_view{}; }

std::string instOf(const Block& k) { return k.label.substr(0, k.label.find(sep)); }

std::string entOf(const Block& k) { return k.label.substr(k.label.find(sep) + sep.size()); }

bool drives(const Level& l, const End& e) {
  const Dir d = l.blocks[e.block].pins[e.pin].dir;
  return d == Dir::Out || d == Dir::Buffer;
}

bool reads(const Level& l, const End& e) { return l.blocks[e.block].pins[e.pin].dir == Dir::In; }

struct Elem {
  int unit = -1;
  int net = -1;
};

struct Tree {
  bool on = false;
  bool bus = false;
  int lo = INT_MAX;
  int hi = -1;
  int band = -1;
  int bandY = 0;
  std::vector<int> dummyY;
  std::vector<int> spanLo, spanHi, x;
};

class Layout {
public:
  Layout(const Level& l, const TextMetrics& tm, bool wires)
      : l_(l), tm_(tm), wires_(wires), fh_(tm.height), pitch_(roundTo(tm.height + pinAir, 0)), track_(tm.height / 2 + trackAir), header_(tm.height + 2 * gap),
        ext_(tm.height + lineGap) {}

  Geometry run() {
    const std::size_t n = l_.blocks.size();
    g_.boxes.resize(n);
    g_.pins.resize(n);
    g_.pinSides.resize(n);
    unitOf_.resize(n);
    depth_.resize(n);
    pinNets_.resize(n);
    for (std::size_t b = 0; b < n; ++b) {
      const int p = l_.blocks[b].parent;
      unitOf_[b] = p < 0 ? static_cast<int>(b) : unitOf_[p];
      depth_[b] = p < 0 ? 0 : depth_[p] + 1;
      pinNets_[b].resize(l_.blocks[b].pins.size());
      if (p < 0) units_.push_back(static_cast<int>(b));
    }
    for (std::size_t b = n; b-- > 0;) size(static_cast<int>(b));
    for (const auto& net : l_.nets) glob_.push_back(!wires_ && global(net));
    edges();
    layers();
    nets();
    order();
    columns();
    margins();
    place();
    spans();
    bottom();
    wires();
    stubs();
    junctions();
    labels();
    netLabels();
    return std::move(g_);
  }

private:
  [[nodiscard]] int tw(std::string_view s) const { return tm_.width(s); }
  [[nodiscard]] const Pin& pin(const End& e) const { return l_.blocks[e.block].pins[e.pin]; }
  [[nodiscard]] int ext(int b) const { return l_.blocks[b].kind == BlockKind::Group ? 0 : ext_; }
  [[nodiscard]] static int par(int col) { return (col % 2) * halfGrid; }
  [[nodiscard]] std::span<const int> netsOf(const Elem& e) const {
    return e.unit >= 0 ? std::span<const int>(unitNets_[e.unit]) : std::span<const int>(&e.net, 1);
  }

  void size(int b) {
    const Block& k = l_.blocks[b];
    Rect& r = g_.boxes[b];
    if (k.kind == BlockKind::Group) {
      int w = tw(k.label) + 2 * pad;
      int h = header_;
      for (std::size_t c = 0; c < l_.blocks.size(); ++c) {
        if (l_.blocks[c].parent != b) continue;
        w = std::max(w, g_.boxes[c].w + 2 * pad);
        h += ext(static_cast<int>(c)) + g_.boxes[c].h + pad + grid;
      }
      r.w = w;
      r.h = h + pad;
      return;
    }
    int left = 0;
    int right = 0;
    int nl = 0;
    int nr = 0;
    for (const auto& p : k.pins) {
      const bool l = sideOf(p.dir) == Side::Left;
      (l ? left : right) = std::max(l ? left : right, tw(pinText(p)));
      ++(l ? nl : nr);
    }
    const std::string_view tag = markOf(k);
    const int ip = tag.empty() ? 0 : tw(tag) + pad;
    r.w = std::max({minBox, tw(entOf(k)) + 2 * pad + ip, tw(instOf(k)), left + right + 2 * (marker + gap) + midGap});
    r.h = header_ + std::max({nl, nr, 1}) * pitch_;
  }

  void edges() {
    succ_.resize(l_.blocks.size());
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      if (glob_[ni]) continue;
      const Net& net = l_.nets[ni];
      for (const auto& a : net.ends) {
        for (const auto& b : net.ends) {
          if (a.block < 0 || b.block < 0 || unitOf_[a.block] == unitOf_[b.block]) continue;
          if (drives(l_, a) && reads(l_, b)) succ_[unitOf_[a.block]].push_back(unitOf_[b.block]);
        }
      }
    }
  }

  void dfs(int u, std::vector<int>& state, std::vector<int>& post) {
    state[u] = 1;
    auto& s = succ_[u];
    s.erase(std::remove_if(s.begin(), s.end(), [&](int v) { return state[v] == 1; }), s.end());
    for (const int v : s)
      if (state[v] == 0) dfs(v, state, post);
    state[u] = 2;
    post.push_back(u);
  }

  void layers() {
    std::vector<int> state(l_.blocks.size());
    std::vector<int> post;
    for (const int u : units_)
      if (state[u] == 0) dfs(u, state, post);
    layer_.assign(l_.blocks.size(), 0);
    for (auto it = post.rbegin(); it != post.rend(); ++it)
      for (const int v : succ_[*it]) layer_[v] = std::max(layer_[v], layer_[*it] + 1);
    for (const int u : units_) nL_ = std::max(nL_, layer_[u] + 1);
    rows_.resize(nL_);
    for (const int u : units_) rows_[layer_[u]].push_back({u, -1});
  }

  [[nodiscard]] int chan(const End& e) const {
    if (e.block < 0) {
      const Side s = portSide(l_.ports[e.pin].dir);
      return s == Side::Left ? 0 : s == Side::Right ? nL_ : -1;
    }
    return layer_[unitOf_[e.block]] + static_cast<int>(sideOf(pin(e).dir) == Side::Right);
  }

  [[nodiscard]] bool dup(const Net& net, std::size_t k) const {
    const End& e = net.ends[k];
    for (std::size_t i = 0; i < k; ++i)
      if (net.ends[i].block == e.block && net.ends[i].pin == e.pin) return true;
    return false;
  }

  [[nodiscard]] int jog(int ni, const End& e) const {
    const auto& v = pinNets_[e.block][e.pin];
    return static_cast<int>(std::find(v.begin(), v.end(), ni) - v.begin());
  }

  void nets() {
    trees_.resize(l_.nets.size());
    unitNets_.resize(l_.blocks.size());
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      const Net& net = l_.nets[ni];
      Tree& t = trees_[ni];
      t.on = !net.name.empty() && net.ends.size() >= 2 && !glob_[ni];
      for (const auto& e : net.ends) {
        if (e.block < 0) {
          t.bus = t.bus || l_.ports[e.pin].bus;
          if (chan(e) < 0) t.band = e.pin;
          continue;
        }
        auto& pn = pinNets_[e.block][e.pin];
        if (pn.empty() || pn.back() != static_cast<int>(ni)) pn.push_back(static_cast<int>(ni));
        t.bus = t.bus || pin(e).bus || e.kind == AssocKind::Partial;
        if (!t.on) continue;
        auto& un = unitNets_[unitOf_[e.block]];
        if (un.empty() || un.back() != static_cast<int>(ni)) un.push_back(static_cast<int>(ni));
      }
      if (!t.on) continue;
      for (const auto& e : net.ends) {
        const int c = chan(e);
        if (c < 0) continue;
        t.lo = std::min(t.lo, c);
        t.hi = std::max(t.hi, c);
      }
      for (int L = t.lo; L < t.hi; ++L) rows_[L].push_back({-1, static_cast<int>(ni)});
      t.dummyY.resize(static_cast<std::size_t>(t.hi - t.lo));
      const auto nc = static_cast<std::size_t>(t.hi - t.lo) + 1;
      t.spanLo.assign(nc, INT_MAX);
      t.spanHi.assign(nc, INT_MIN);
      t.x.resize(nc);
    }
  }

  void sweep(int L, int R) {
    std::vector<double> sum(l_.nets.size());
    std::vector<int> cnt(l_.nets.size());
    for (std::size_t i = 0; i < rows_[R].size(); ++i) {
      for (const int ni : netsOf(rows_[R][i])) {
        sum[ni] += static_cast<double>(i);
        ++cnt[ni];
      }
    }
    std::vector<std::pair<double, std::size_t>> keys;
    for (std::size_t i = 0; i < rows_[L].size(); ++i) {
      double s = 0;
      int c = 0;
      for (const int ni : netsOf(rows_[L][i])) {
        s += sum[ni];
        c += cnt[ni];
      }
      keys.emplace_back(c > 0 ? s / c : static_cast<double>(i), i);
    }
    stableSort(keys, [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<Elem> row;
    row.reserve(keys.size());
    for (const auto& k : keys) row.push_back(rows_[L][k.second]);
    rows_[L] = std::move(row);
  }

  void order() {
    for (int it = 0; it < sweeps; ++it) {
      for (int L = 1; L < nL_; ++L) sweep(L, L - 1);
      for (int L = nL_ - 2; L >= 0; --L) sweep(L, L + 1);
    }
  }

  void columns() {
    colW_.assign(static_cast<std::size_t>(nL_), 0);
    for (const int u : units_) colW_[layer_[u]] = std::max(colW_[layer_[u]], g_.boxes[u].w);
  }

  [[nodiscard]] std::string stubText(const End& e) const { return e.kind == AssocKind::Partial ? slice(e.text) : std::string(e.text); }

  [[nodiscard]] int reach(std::size_t ni, const End& e) const {
    if (!trees_[ni].on) return stubLen + gap + (e.kind == AssocKind::Open ? marker : 0) + tw(stubText(e));
    return e.kind == AssocKind::Partial ? marker + gap + tw(slice(e.text)) : 0;
  }

  void margins() {
    const auto nc = static_cast<std::size_t>(nL_) + 1;
    mL_.assign(nc, 2 * gap);
    mR_.assign(nc, 2 * gap);
    tracks_.assign(nc, 0);
    for (const auto& t : trees_)
      for (int c = t.lo; c <= t.hi; ++c) ++tracks_[c];
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      const Net& net = l_.nets[ni];
      for (std::size_t k = 0; k < net.ends.size(); ++k) {
        const End& e = net.ends[k];
        if (e.block < 0 || dup(net, k)) continue;
        const int L = layer_[unitOf_[e.block]];
        const int inset = depth_[e.block] * pad;
        if (sideOf(pin(e).dir) == Side::Left) {
          mR_[L] = std::max(mR_[L], reach(ni, e) - inset);
        } else {
          mL_[L + 1] = std::max(mL_[L + 1], reach(ni, e) - (colW_[L] - inset - g_.boxes[e.block].w));
        }
      }
    }
    for (const auto& p : l_.ports) {
      const Side s = portSide(p.dir);
      const int w = marker + 2 * gap + tw(pinText(p));
      if (s == Side::Left) mL_[0] = std::max(mL_[0], w);
      if (s == Side::Right) mR_[nL_] = std::max(mR_[nL_], w);
    }
  }

  [[nodiscard]] int chanW(int c) const { return mL_[c] + (tracks_[c] + 1) * track_ + mR_[c]; }

  void stack(int b, Pt at, int residue) {
    const int x = at.x;
    Rect& r = g_.boxes[b];
    r.x = x;
    r.y = roundTo(at.y + header_ + pitch_ / 2, residue) - header_ - pitch_ / 2;
    int cy = r.y + header_;
    for (std::size_t c = 0; c < l_.blocks.size(); ++c) {
      if (l_.blocks[c].parent != b) continue;
      stack(static_cast<int>(c), {x + pad, cy + ext(static_cast<int>(c))}, residue);
      cy = g_.boxes[c].y + g_.boxes[c].h + pad;
    }
    int rowL = 0;
    int rowR = 0;
    for (const auto& p : l_.blocks[b].pins) {
      const Side s = sideOf(p.dir);
      int& row = s == Side::Left ? rowL : rowR;
      g_.pins[b].push_back({s == Side::Left ? x : x + r.w, r.y + header_ + row * pitch_ + pitch_ / 2});
      g_.pinSides[b].push_back(s);
      ++row;
    }
  }

  void place() {
    g_.frame.x = frameMargin;
    g_.frame.y = frameMargin;
    g_.title = fh_ + 2 * gap;
    int x = g_.frame.x;
    chanX_.resize(static_cast<std::size_t>(nL_) + 1);
    colX_.resize(static_cast<std::size_t>(nL_));
    for (int c = 0; c < nL_; ++c) {
      chanX_[c] = x;
      colX_[c] = x + chanW(c);
      x = colX_[c] + colW_[c];
    }
    chanX_[nL_] = x;
    right_ = x + chanW(nL_);
    const int top = g_.frame.y + g_.title + pad;
    int nIn = 0;
    int nOut = 0;
    for (const auto& p : l_.ports) {
      nIn += static_cast<int>(portSide(p.dir) == Side::Left);
      nOut += static_cast<int>(portSide(p.dir) == Side::Right);
    }
    std::vector<int> heights(rows_.size());
    int maxH = (std::max(nIn, nOut) + 1) * pitch_;
    for (std::size_t L = 0; L < rows_.size(); ++L) {
      for (const auto& e : rows_[L]) heights[L] += (e.unit >= 0 ? ext(e.unit) + g_.boxes[e.unit].h + grid : track_) + pad;
      maxH = std::max(maxH, heights[L]);
    }
    for (int L = 0; L < nL_; ++L) {
      int cy = top + (maxH - heights[L]) / 2;
      for (const auto& e : rows_[L]) {
        if (e.unit >= 0) {
          stack(e.unit, {colX_[L], cy + ext(e.unit)}, par(L));
          cy = g_.boxes[e.unit].y + g_.boxes[e.unit].h + pad;
          continue;
        }
        Tree& t = trees_[e.net];
        t.dummyY[L - t.lo] = roundTo(cy, 1 + 2 * (L % 2));
        cy += track_ + pad;
      }
    }
    bottom_ = top + maxH;
    const int yIn = roundTo(top + pitch_ / 2, halfGrid);
    const int yOut = roundTo(top + pitch_ / 2, par(nL_));
    int iIn = 0;
    int iOut = 0;
    for (const auto& p : l_.ports) {
      const Side s = portSide(p.dir);
      g_.portSides.push_back(s);
      g_.ports.push_back({0, s == Side::Left ? yIn + iIn * pitch_ : yOut + iOut * pitch_});
      iIn += static_cast<int>(s == Side::Left);
      iOut += static_cast<int>(s == Side::Right);
    }
  }

  [[nodiscard]] Pt at(const End& e) const { return e.block < 0 ? g_.ports[e.pin] : g_.pins[e.block][e.pin]; }

  [[nodiscard]] int branchY(int ni, const End& e) const { return at(e).y + (e.block < 0 ? 0 : jogY(jog(ni, e))); }

  void spans() {
    int nBand = 0;
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      Tree& t = trees_[ni];
      if (!t.on) continue;
      const auto add = [&](int c, int y) {
        auto& lo = t.spanLo[c - t.lo];
        auto& hi = t.spanHi[c - t.lo];
        lo = std::min(lo, y);
        hi = std::max(hi, y);
      };
      for (const auto& e : l_.nets[ni].ends) {
        const int c = chan(e);
        if (c >= 0) add(c, branchY(static_cast<int>(ni), e));
      }
      for (int L = t.lo; L < t.hi; ++L) {
        add(L, t.dummyY[L - t.lo]);
        add(L + 1, t.dummyY[L - t.lo]);
      }
      if (t.band < 0) continue;
      t.bandY = bottom_ + pad + nBand++ * track_;
      add(t.lo, t.bandY);
    }
    bandH_ = nBand * track_;
    for (int c = 0; c <= nL_; ++c) {
      std::vector<std::pair<int, int>> keys;
      for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
        const Tree& t = trees_[ni];
        if (c < t.lo || c > t.hi) continue;
        keys.emplace_back(t.spanLo[c - t.lo] + t.spanHi[c - t.lo], static_cast<int>(ni));
      }
      stableSort(keys, std::less<>());
      for (std::size_t r = 0; r < keys.size(); ++r) {
        Tree& t = trees_[keys[r].second];
        t.x[c - t.lo] = (chanX_[c] + mL_[c] + track_ * static_cast<int>(r + 1)) | 1;
      }
    }
  }

  void bottom() {
    int x = g_.frame.x + 2 * pad;
    int nBot = 0;
    for (std::size_t i = 0; i < l_.ports.size(); ++i) {
      if (g_.portSides[i] != Side::Bottom) continue;
      g_.ports[i].x = x & ~1;
      x += gap + tw(pinText(l_.ports[i])) + 2 * pad;
      ++nBot;
    }
    g_.frame.w = std::max(right_, x) - g_.frame.x;
    g_.frame.h = bottom_ + pad + bandH_ + (nBot > 0 ? fh_ + 2 * gap : 0) - g_.frame.y;
    for (std::size_t i = 0; i < l_.ports.size(); ++i) {
      const Side s = g_.portSides[i];
      if (s == Side::Left) g_.ports[i].x = g_.frame.x;
      if (s == Side::Right) g_.ports[i].x = g_.frame.x + g_.frame.w;
      if (s == Side::Bottom) g_.ports[i].y = g_.frame.y + g_.frame.h;
    }
  }

  void wires() {
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      const Tree& t = trees_[ni];
      if (!t.on) continue;
      const Net& net = l_.nets[ni];
      const int id = static_cast<int>(ni);
      for (std::size_t k = 0; k < net.ends.size(); ++k) {
        const End& e = net.ends[k];
        const int c = chan(e);
        if (c < 0 || dup(net, k)) continue;
        const Pt p = at(e);
        const int y = branchY(id, e);
        const bool bus = e.kind == AssocKind::Partial ? pin(e).bus : t.bus;
        if (y != p.y) g_.segs.push_back({p, {p.x, y}, id, bus});
        g_.segs.push_back({{p.x, y}, {t.x[c - t.lo], y}, id, bus, false, false, bus});
      }
      for (int c = t.lo; c <= t.hi; ++c) {
        const int lo = t.spanLo[c - t.lo];
        const int hi = t.spanHi[c - t.lo];
        if (lo < hi) g_.segs.push_back({{t.x[c - t.lo], lo}, {t.x[c - t.lo], hi}, id, t.bus});
      }
      for (int L = t.lo; L < t.hi; ++L) g_.segs.push_back({{t.x[L - t.lo], t.dummyY[L - t.lo]}, {t.x[L + 1 - t.lo], t.dummyY[L - t.lo]}, id, t.bus});
      if (t.band < 0) continue;
      const Pt p = g_.ports[t.band];
      g_.segs.push_back({{t.x[0], t.bandY}, {p.x, t.bandY}, id, t.bus});
      g_.segs.push_back({{p.x, t.bandY}, p, id, t.bus, false, false, t.bus});
    }
  }

  void stubs() {
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      if (trees_[ni].on) continue;
      const Net& net = l_.nets[ni];
      const int id = static_cast<int>(ni);
      for (std::size_t k = 0; k < net.ends.size(); ++k) {
        const End& e = net.ends[k];
        const Pt p = at(e);
        if (e.block < 0) {
          const Side sd = portSide(l_.ports[e.pin].dir);
          const int dx = sd == Side::Left ? stubLen : sd == Side::Right ? -stubLen : 0;
          g_.segs.push_back({p, {p.x + dx, dx == 0 ? p.y - stubLen : p.y}, id, l_.ports[e.pin].bus});
          continue;
        }
        const int y = branchY(id, e);
        const int dir = sideOf(pin(e).dir) == Side::Left ? -1 : 1;
        const int x = p.x + dir * stubLen;
        const bool marked = e.kind == AssocKind::Open || e.kind == AssocKind::Expr;
        const bool cross = e.kind == AssocKind::Open;
        const bool bus = pin(e).bus;
        if (y != p.y) g_.segs.push_back({p, {p.x, y}, id, bus, marked});
        g_.segs.push_back({{p.x, y}, {x, y}, id, bus, marked, cross, bus});
        const std::string text = stubText(e);
        const int w = tw(text);
        const int off = gap + (cross ? marker : 0);
        g_.labels.push_back({{dir > 0 ? x + off : x - off - w, y == p.y ? y - fh_ / 2 : y + 1, w, fh_}, text, LabelKind::Stub, id});
      }
    }
  }

  void junctions() {
    std::map<int, std::vector<const Seg*>> byNet;
    for (const auto& s : g_.segs) byNet[s.net].push_back(&s);
    for (const auto& [net, segs] : byNet) {
      std::map<std::pair<int, int>, int> deg;
      for (const Seg* s : segs) {
        ++deg[{s->a.x, s->a.y}];
        ++deg[{s->b.x, s->b.y}];
      }
      for (auto& [p, d] : deg) {
        for (const Seg* s : segs) {
          const bool h = s->a.y == s->b.y;
          const int lo = h ? std::min(s->a.x, s->b.x) : std::min(s->a.y, s->b.y);
          const int hi = h ? std::max(s->a.x, s->b.x) : std::max(s->a.y, s->b.y);
          const int along = h ? p.first : p.second;
          const int across = h ? p.second : p.first;
          if (across == (h ? s->a.y : s->a.x) && along > lo && along < hi) d += 2;
        }
        if (d >= 3) g_.junctions.push_back({{p.first, p.second}, net});
      }
    }
  }

  void label(Rect r, std::string text, LabelKind k, int net = -1) { g_.labels.push_back({r, std::move(text), k, net}); }

  void labels() {
    for (std::size_t b = 0; b < l_.blocks.size(); ++b) {
      const Block& k = l_.blocks[b];
      const Rect& r = g_.boxes[b];
      if (k.kind == BlockKind::Group) {
        label({r.x + pad, r.y + gap, tw(k.label), fh_}, k.label, LabelKind::Group);
        continue;
      }
      const std::string inst = instOf(k);
      const std::string ent = entOf(k);
      if (!inst.empty()) label({r.x, r.y - lineGap - fh_, tw(inst), fh_}, inst, LabelKind::Instance);
      label({r.x + pad, r.y + gap, tw(ent), fh_}, ent, LabelKind::Entity);
      const std::string_view tag = markOf(k);
      if (!tag.empty()) label({r.x + r.w - pad - tw(tag), r.y + gap, tw(tag), fh_}, std::string(tag), LabelKind::Ip);
      for (std::size_t i = 0; i < k.pins.size(); ++i) {
        const std::string text = pinText(k.pins[i]);
        const int w = tw(text);
        const Pt p = g_.pins[b][i];
        const int x = g_.pinSides[b][i] == Side::Left ? p.x + marker + gap : p.x - marker - gap - w;
        label({x, p.y - fh_ / 2, w, fh_}, text, LabelKind::Pin);
      }
    }
    for (std::size_t i = 0; i < l_.ports.size(); ++i) {
      const std::string text = pinText(l_.ports[i]);
      const int w = tw(text);
      const Pt p = g_.ports[i];
      const Side s = g_.portSides[i];
      const Rect r = s == Side::Left    ? Rect{p.x + marker + gap, p.y - lineGap - fh_, w, fh_}
                     : s == Side::Right ? Rect{p.x - marker - gap - w, p.y - lineGap - fh_, w, fh_}
                                        : Rect{p.x + gap, p.y - gap - fh_, w, fh_};
      label(r, text, LabelKind::Port);
    }
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      if (!trees_[ni].on) continue;
      const Net& net = l_.nets[ni];
      for (std::size_t k = 0; k < net.ends.size(); ++k) {
        const End& e = net.ends[k];
        if (e.kind != AssocKind::Partial || dup(net, k)) continue;
        const std::string text = slice(e.text);
        const int w = tw(text);
        const Pt p = at(e);
        const int y = branchY(static_cast<int>(ni), e);
        const int x = sideOf(pin(e).dir) == Side::Left ? p.x - marker - gap - w : p.x + marker + gap;
        label({x, y - lineGap - fh_, w, fh_}, text, LabelKind::Slice, static_cast<int>(ni));
      }
    }
  }

  [[nodiscard]] bool fits(const Rect& r) const {
    if (r.y < g_.frame.y + g_.title) return false;
    for (const auto& l : g_.labels)
      if (r.x < l.r.x + l.r.w && l.r.x < r.x + r.w && r.y < l.r.y + l.r.h && l.r.y < r.y + r.h) return false;
    for (std::size_t b = 0; b < g_.boxes.size(); ++b) {
      const Rect& o = g_.boxes[b];
      if (l_.blocks[b].kind != BlockKind::Group && r.x < o.x + o.w && o.x < r.x + r.w && r.y < o.y + o.h && o.y < r.y + r.h) return false;
    }
    for (const auto& s : g_.segs) {
      const bool h = s.a.y == s.b.y;
      const int lo = h ? std::min(s.a.x, s.b.x) : std::min(s.a.y, s.b.y);
      const int hi = h ? std::max(s.a.x, s.b.x) : std::max(s.a.y, s.b.y);
      const int at = h ? s.a.y : s.a.x;
      const int r0 = h ? r.y : r.x;
      const int r1 = h ? r.y + r.h : r.x + r.w;
      const int q0 = h ? r.x : r.y;
      const int q1 = h ? r.x + r.w : r.y + r.h;
      if (at > r0 && at < r1 && lo < q1 && hi > q0) return false;
    }
    return true;
  }

  void netLabels() {
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      const Net& net = l_.nets[ni];
      if (!trees_[ni].on || std::any_of(net.ends.begin(), net.ends.end(), [](const End& e) { return e.block < 0; })) continue;
      std::vector<std::pair<int, const Seg*>> cands;
      for (const auto& s : g_.segs)
        if (s.net == static_cast<int>(ni) && s.a.y == s.b.y) cands.emplace_back(-std::abs(s.b.x - s.a.x), &s);
      stableSort(cands, [](const auto& a, const auto& b) { return a.first < b.first; });
      const std::string text(net.name);
      const int w = tw(text);
      for (const auto& [len, s] : cands) {
        const Rect r{std::min(s->a.x, s->b.x) + (-len - w) / 2, s->a.y - lineGap - fh_, w, fh_};
        if (w + 2 * gap > -len || !fits(r)) continue;
        label(r, text, LabelKind::Net, static_cast<int>(ni));
        break;
      }
    }
  }

  const Level& l_;
  const TextMetrics& tm_;
  const bool wires_;
  std::vector<bool> glob_;
  const int fh_;
  const int pitch_;
  const int track_;
  const int header_;
  const int ext_;
  Geometry g_;
  std::vector<int> unitOf_, units_, layer_, depth_;
  std::vector<std::vector<int>> succ_, unitNets_;
  std::vector<std::vector<std::vector<int>>> pinNets_;
  std::vector<std::vector<Elem>> rows_;
  std::vector<Tree> trees_;
  std::vector<int> colW_, colX_, chanX_, mL_, mR_, tracks_;
  int nL_ = 0;
  int right_ = 0;
  int bottom_ = 0;
  int bandH_ = 0;
};

}

bool global(const Net& n) {
  std::string s;
  for (const char c : n.name) s += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  bool hit = false;
  for (std::size_t b = 0; !hit && b <= s.size();) {
    const std::size_t e = std::min(s.find('_', b), s.size());
    const std::string_view t = std::string_view(s).substr(b, e - b);
    hit = t.starts_with("clk") || t.starts_with("clock") || t.starts_with("rst") || t.starts_with("reset") || t.ends_with("clk") || t.ends_with("clock");
    b = e + 1;
  }
  return hit && n.ends.size() >= minGlobal;
}

Geometry layout(const Level& l, const TextMetrics& tm, bool wires) {
  const std::size_t nb = l.blocks.size();
  if (std::none_of(l.blocks.begin(), l.blocks.end(), [](const Block& b) { return b.hidden; })) return Layout(l, tm, wires).run();
  std::vector<int> idx(nb, -1);
  Level c{l.ent, l.arch, l.ports, {}, l.nets, {}};
  for (std::size_t b = 0; b < nb; ++b) {
    if (l.blocks[b].hidden) continue;
    idx[b] = static_cast<int>(c.blocks.size());
    c.blocks.push_back(l.blocks[b]);
  }
  for (auto& k : c.blocks) k.parent = k.parent < 0 ? -1 : idx[k.parent];
  for (auto& n : c.nets)
    for (auto& e : n.ends) e.block = e.block < 0 ? -1 : idx[e.block];
  Geometry g = Layout(c, tm, wires).run();
  Geometry o = g;
  o.boxes.assign(nb, {});
  o.pins.assign(nb, {});
  o.pinSides.assign(nb, {});
  for (std::size_t b = 0; b < nb; ++b) {
    if (idx[b] < 0) continue;
    o.boxes[b] = g.boxes[idx[b]];
    o.pins[b] = std::move(g.pins[idx[b]]);
    o.pinSides[b] = std::move(g.pinSides[idx[b]]);
  }
  return o;
}

}
