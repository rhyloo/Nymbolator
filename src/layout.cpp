#include "layout.hpp"
#include <algorithm>

namespace vv {

Side sideOf(Dir d) { return d == Dir::In || d == Dir::Unknown ? Side::Left : Side::Right; }

namespace {

bool drives(const Level& l, const End& e) {
  if (e.block < 0) return l.ports[e.pin].dir == Dir::In;
  const Dir d = l.blocks[e.block].pins[e.pin].dir;
  return d == Dir::Out || d == Dir::Buffer;
}

bool reads(const Level& l, const End& e) { return l.blocks[e.block].pins[e.pin].dir == Dir::In; }

class Layout {
public:
  Layout(const Level& l, const std::function<int(std::string_view)>& tw) : l_(l), tw_(tw) {}

  Geometry run() {
    const std::size_t n = l_.blocks.size();
    g_.boxes.resize(n);
    g_.pins.resize(n);
    g_.pinSides.resize(n);
    unitOf_.resize(n);
    for (std::size_t b = 0; b < n; ++b) {
      const int p = l_.blocks[b].parent;
      unitOf_[b] = p < 0 ? static_cast<int>(b) : unitOf_[p];
      if (p < 0) units_.push_back(static_cast<int>(b));
    }
    for (std::size_t b = n; b-- > 0;) size(static_cast<int>(b));
    edges();
    layers();
    order();
    channels();
    place();
    wires();
    return std::move(g_);
  }

private:
  [[nodiscard]] int maxText(const std::vector<Pin>& pins, Side s) const {
    int w = 0;
    for (const auto& p : pins)
      if (sideOf(p.dir) == s) w = std::max(w, tw_(p.name));
    return w;
  }

  void size(int b) {
    const Block& k = l_.blocks[b];
    Rect& r = g_.boxes[b];
    r.w = std::max(geo::minBox, tw_(k.label) + 2 * geo::pad + (k.bind.ip ? tw_("IP") + geo::pad : 0));
    if (k.kind == BlockKind::Group) {
      int h = geo::header;
      for (std::size_t c = 0; c < l_.blocks.size(); ++c) {
        if (l_.blocks[c].parent != b) continue;
        r.w = std::max(r.w, g_.boxes[c].w + 2 * geo::pad);
        h += g_.boxes[c].h + geo::pad;
      }
      r.h = h + geo::pad;
      return;
    }
    const auto left = std::count_if(k.pins.begin(), k.pins.end(), [](const Pin& p) { return sideOf(p.dir) == Side::Left; });
    const auto rows = std::max<long>({left, static_cast<long>(k.pins.size()) - left, 1});
    r.w = std::max(r.w, maxText(k.pins, Side::Left) + maxText(k.pins, Side::Right) + 3 * geo::pad);
    r.h = geo::header + static_cast<int>(rows) * geo::pitch + geo::pad;
  }

  void edges() {
    adj_.resize(l_.blocks.size());
    succ_.resize(l_.blocks.size());
    for (const auto& net : l_.nets) {
      for (const auto& a : net.ends) {
        for (const auto& b : net.ends) {
          if (a.block < 0 || b.block < 0 || unitOf_[a.block] == unitOf_[b.block]) continue;
          adj_[unitOf_[a.block]].push_back(unitOf_[b.block]);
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
    for (const int u : units_) nLayers_ = std::max(nLayers_, layer_[u] + 1);
    rows_.resize(nLayers_);
    for (const int u : units_) rows_[layer_[u]].push_back(u);
  }

  void sweep(int l, int ref) {
    std::vector<int> pos(l_.blocks.size(), -1);
    for (std::size_t i = 0; i < rows_[ref].size(); ++i) pos[rows_[ref][i]] = static_cast<int>(i);
    std::vector<std::pair<double, int>> keys;
    for (std::size_t i = 0; i < rows_[l].size(); ++i) {
      const int u = rows_[l][i];
      double sum = 0;
      int cnt = 0;
      for (const int v : adj_[u]) {
        if (pos[v] < 0) continue;
        sum += pos[v];
        ++cnt;
      }
      keys.emplace_back(cnt > 0 ? sum / cnt : static_cast<double>(i), u);
    }
    std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (std::size_t i = 0; i < keys.size(); ++i) rows_[l][i] = keys[i].second;
  }

  void order() {
    for (int it = 0; it < 4; ++it) {
      for (int l = 1; l < nLayers_; ++l) sweep(l, l - 1);
      for (int l = nLayers_ - 2; l >= 0; --l) sweep(l, l + 1);
    }
  }

  [[nodiscard]] Side sideAt(const End& e) const {
    if (e.block >= 0) return sideOf(l_.blocks[e.block].pins[e.pin].dir);
    const Dir d = l_.ports[e.pin].dir;
    return d == Dir::In ? Side::Left : d == Dir::Inout ? Side::Bottom : Side::Right;
  }

  [[nodiscard]] int channelOf(const End& e) const {
    const Side s = sideAt(e);
    if (e.block < 0) return s == Side::Left ? 0 : s == Side::Right ? nLayers_ : -1;
    return layer_[unitOf_[e.block]] + static_cast<int>(s == Side::Right);
  }

  [[nodiscard]] static bool isStub(const Net& net) { return net.name.empty() || net.ends.size() < 2; }

  [[nodiscard]] std::size_t source(const Net& net) const {
    const auto it = std::find_if(net.ends.begin(), net.ends.end(), [&](const End& e) { return drives(l_, e); });
    return it != net.ends.end() ? static_cast<std::size_t>(it - net.ends.begin()) : 0;
  }

  void channels() {
    tracks_.resize(static_cast<std::size_t>(nLayers_) + 1);
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      const Net& net = l_.nets[ni];
      if (isStub(net)) continue;
      const std::size_t s = source(net);
      for (std::size_t k = 0; k < net.ends.size(); ++k) {
        const int c = channelOf(net.ends[k]);
        if (k == s || c < 0) continue;
        auto& t = tracks_[c];
        if (std::find(t.begin(), t.end(), ni) == t.end()) t.push_back(ni);
      }
    }
  }

  void stack(int b, int x, int y) {
    Rect& r = g_.boxes[b];
    r.x = x;
    r.y = y;
    const Block& k = l_.blocks[b];
    int cy = y + geo::header;
    for (std::size_t c = 0; c < l_.blocks.size(); ++c) {
      if (l_.blocks[c].parent != b) continue;
      stack(static_cast<int>(c), x + geo::pad, cy);
      cy += g_.boxes[c].h + geo::pad;
    }
    int rowL = 0;
    int rowR = 0;
    for (const auto& p : k.pins) {
      const Side s = sideOf(p.dir);
      int& row = s == Side::Left ? rowL : rowR;
      g_.pins[b].push_back({s == Side::Left ? x : x + r.w, y + geo::header + row * geo::pitch + geo::pitch / 2});
      g_.pinSides[b].push_back(s);
      ++row;
    }
  }

  void place() {
    const auto& ps = l_.ports;
    const int portPitch = 2 * geo::pitch;
    int nIn = 0;
    int nOut = 0;
    int nBot = 0;
    for (std::size_t i = 0; i < ps.size(); ++i) {
      const Side s = sideAt({-1, static_cast<int>(i), AssocKind::Resolved, {}});
      nIn += static_cast<int>(s == Side::Left);
      nOut += static_cast<int>(s == Side::Right);
      nBot += static_cast<int>(s == Side::Bottom);
    }
    std::vector<int> heights(rows_.size());
    int maxH = std::max(nIn, nOut) * portPitch;
    for (std::size_t l = 0; l < rows_.size(); ++l) {
      for (const int u : rows_[l]) heights[l] += g_.boxes[u].h + geo::gapY;
      maxH = std::max(maxH, heights[l]);
    }
    const auto chanW = [&](int c) { return geo::channel + geo::track * static_cast<int>(tracks_[c].size()); };
    const int top = geo::margin + geo::header + geo::gapY;
    int x = geo::margin + geo::pad + maxText(ps, Side::Left);
    chanX_.resize(tracks_.size());
    for (int l = 0; l < nLayers_; ++l) {
      chanX_[l] = x;
      x += chanW(l);
      int w = 0;
      int y = top + (maxH - heights[l]) / 2;
      for (const int u : rows_[l]) {
        stack(u, x, y);
        y += g_.boxes[u].h + geo::gapY;
        w = std::max(w, g_.boxes[u].w);
      }
      x += w;
    }
    chanX_[nLayers_] = x;
    x += chanW(nLayers_) + maxText(ps, Side::Right) + geo::pad;
    const int frameH = geo::header + geo::gapY + maxH + (nBot > 0 ? portPitch : 0);
    g_.frame = {geo::margin, geo::margin, std::max(x, geo::margin + nBot * geo::bottomPitch) - geo::margin + geo::pad, frameH};
    int iIn = 0;
    int iOut = 0;
    int iBot = 0;
    for (std::size_t i = 0; i < ps.size(); ++i) {
      const Side s = sideAt({-1, static_cast<int>(i), AssocKind::Resolved, {}});
      g_.portSides.push_back(s);
      if (s == Side::Left) {
        g_.ports.push_back({g_.frame.x, top + iIn++ * portPitch + geo::pitch / 2});
      } else if (s == Side::Right) {
        g_.ports.push_back({g_.frame.x + g_.frame.w, top + iOut++ * portPitch + geo::pitch / 2});
      } else {
        g_.ports.push_back({g_.frame.x + geo::header + iBot++ * geo::bottomPitch, g_.frame.y + g_.frame.h});
      }
    }
  }

  [[nodiscard]] Pt at(const End& e) const { return e.block < 0 ? g_.ports[e.pin] : g_.pins[e.block][e.pin]; }

  [[nodiscard]] bool bus(const End& e) const { return e.block < 0 ? l_.ports[e.pin].bus : l_.blocks[e.block].pins[e.pin].bus; }

  void wires() {
    for (std::size_t ni = 0; ni < l_.nets.size(); ++ni) {
      const Net& net = l_.nets[ni];
      if (isStub(net)) {
        for (const auto& e : net.ends) {
          const Pt p = at(e);
          const Side s = sideAt(e);
          const int dx = s == Side::Left ? -geo::stub : s == Side::Right ? geo::stub : 0;
          const int dy = s == Side::Bottom ? geo::stub : 0;
          g_.wires.push_back({{p, {p.x + dx, p.y + dy}}, e.kind == AssocKind::Partial ? slice(e.text) : std::string(e.text), bus(e), e.kind != AssocKind::Resolved});
        }
        continue;
      }
      const std::size_t s = source(net);
      const End& se = net.ends[s];
      const Pt a = at(se);
      bool first = true;
      for (std::size_t k = 0; k < net.ends.size(); ++k) {
        if (k == s) continue;
        const End& e = net.ends[k];
        const Pt b = at(e);
        const int c = channelOf(e);
        const End& lab = e.kind == AssocKind::Partial ? e : se;
        Wire w{{}, lab.kind == AssocKind::Partial ? slice(lab.text) : std::string(first ? net.name : std::string_view()), bus(se) || bus(e),
               se.kind == AssocKind::Partial || e.kind == AssocKind::Partial};
        if (c < 0) {
          w.pts = {a, {b.x, a.y}, b};
        } else {
          const auto& t = tracks_[c];
          const int xv = chanX_[c] + geo::track * (1 + static_cast<int>(std::find(t.begin(), t.end(), ni) - t.begin()));
          w.pts = {a, {xv, a.y}, {xv, b.y}, b};
        }
        g_.wires.push_back(std::move(w));
        first = false;
      }
    }
  }

  const Level& l_;
  const std::function<int(std::string_view)>& tw_;
  Geometry g_;
  std::vector<int> unitOf_, units_, layer_;
  std::vector<std::vector<int>> adj_, succ_, rows_;
  std::vector<std::vector<std::size_t>> tracks_;
  std::vector<int> chanX_;
  int nLayers_ = 0;
};

}

Geometry layout(const Level& l, const std::function<int(std::string_view)>& textWidth) { return Layout(l, textWidth).run(); }

}
