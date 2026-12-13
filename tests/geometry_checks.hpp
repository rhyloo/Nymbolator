#pragma once
#include "layout.hpp"
#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace chk {

inline std::string str(vv::Pt p) { return "(" + std::to_string(p.x) + "," + std::to_string(p.y) + ")"; }
inline std::string str(const vv::Rect& r) { return "[" + std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h) + "]"; }
inline std::string str(const vv::Seg& s) { return "net " + std::to_string(s.net) + " " + str(s.a) + "-" + str(s.b); }
inline std::string str(const vv::Label& l) { return "'" + l.text + "' " + str(l.r); }

inline bool horizontal(const vv::Seg& s) { return s.a.y == s.b.y; }
inline int lo(int a, int b) { return std::min(a, b); }
inline int hi(int a, int b) { return std::max(a, b); }

inline bool overlap(const vv::Rect& a, const vv::Rect& b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }

inline bool crosses(const vv::Seg& s, const vv::Rect& r) {
  if (horizontal(s)) return s.a.y > r.y && s.a.y < r.y + r.h && lo(s.a.x, s.b.x) < r.x + r.w && hi(s.a.x, s.b.x) > r.x;
  return s.a.x > r.x && s.a.x < r.x + r.w && lo(s.a.y, s.b.y) < r.y + r.h && hi(s.a.y, s.b.y) > r.y;
}

inline bool interior(const vv::Seg& s, vv::Pt p) {
  if (horizontal(s)) return p.y == s.a.y && p.x > lo(s.a.x, s.b.x) && p.x < hi(s.a.x, s.b.x);
  return p.x == s.a.x && p.y > lo(s.a.y, s.b.y) && p.y < hi(s.a.y, s.b.y);
}

inline bool on(const vv::Seg& s, vv::Pt p) { return p == s.a || p == s.b || interior(s, p); }

inline std::vector<std::string> overlaps(const vv::Geometry& g) {
  std::vector<std::string> v;
  for (std::size_t i = 0; i < g.labels.size(); ++i) {
    for (std::size_t j = i + 1; j < g.labels.size(); ++j)
      if (overlap(g.labels[i].r, g.labels[j].r)) v.push_back("texto " + str(g.labels[i]) + " pisa " + str(g.labels[j]));
    for (const auto& s : g.segs)
      if (crosses(s, g.labels[i].r)) v.push_back("texto " + str(g.labels[i]) + " cortado por " + str(s));
  }
  return v;
}

inline std::vector<std::string> intoBoxes(const vv::Geometry& g, const vv::Level& l) {
  std::vector<std::string> v;
  for (std::size_t b = 0; b < g.boxes.size(); ++b) {
    if (l.blocks[b].kind == vv::BlockKind::Group) continue;
    for (const auto& s : g.segs)
      if (crosses(s, g.boxes[b])) v.push_back(str(s) + " entra en " + l.blocks[b].label);
  }
  return v;
}

inline std::vector<std::string> collinear(const vv::Geometry& g) {
  std::vector<std::string> v;
  for (std::size_t i = 0; i < g.segs.size(); ++i) {
    for (std::size_t j = i + 1; j < g.segs.size(); ++j) {
      const auto& a = g.segs[i];
      const auto& b = g.segs[j];
      if (a.net == b.net || horizontal(a) != horizontal(b)) continue;
      const bool h = horizontal(a);
      if (h ? a.a.y != b.a.y : a.a.x != b.a.x) continue;
      const int a0 = h ? lo(a.a.x, a.b.x) : lo(a.a.y, a.b.y);
      const int a1 = h ? hi(a.a.x, a.b.x) : hi(a.a.y, a.b.y);
      const int b0 = h ? lo(b.a.x, b.b.x) : lo(b.a.y, b.b.y);
      const int b1 = h ? hi(b.a.x, b.b.x) : hi(b.a.y, b.b.y);
      if (std::min(a1, b1) > std::max(a0, b0)) v.push_back(str(a) + " solapa con " + str(b));
    }
  }
  return v;
}

inline std::map<std::pair<int, int>, int> degrees(const vv::Geometry& g, int net) {
  std::map<std::pair<int, int>, int> d;
  for (const auto& s : g.segs) {
    if (s.net != net || s.a == s.b) continue;
    ++d[{s.a.x, s.a.y}];
    ++d[{s.b.x, s.b.y}];
  }
  for (auto& [p, n] : d)
    for (const auto& s : g.segs)
      if (s.net == net && interior(s, {p.first, p.second})) n += 2;
  return d;
}

inline std::vector<std::string> junctions(const vv::Geometry& g) {
  std::vector<std::string> v;
  std::vector<int> nets;
  for (const auto& s : g.segs) nets.push_back(s.net);
  std::sort(nets.begin(), nets.end());
  nets.erase(std::unique(nets.begin(), nets.end()), nets.end());
  for (const int n : nets) {
    for (const auto& [p, deg] : degrees(g, n)) {
      const vv::Pt pt{p.first, p.second};
      const auto c = std::count(g.junctions.begin(), g.junctions.end(), vv::Junction{pt, n});
      if (deg >= 3 && c != 1) v.push_back("bifurcación de la red " + std::to_string(n) + " en " + str(pt) + " con " + std::to_string(c) + " puntos");
    }
  }
  for (const auto& j : g.junctions) {
    const auto d = degrees(g, j.net);
    const auto it = d.find({j.at.x, j.at.y});
    if (it == d.end() || it->second < 3) v.push_back("punto sin bifurcación en " + str(j.at) + " (red " + std::to_string(j.net) + ")");
    for (const auto& s : g.segs)
      if (s.net != j.net && on(s, j.at)) v.push_back("punto de la red " + std::to_string(j.net) + " sobre " + str(s));
  }
  return v;
}

inline std::vector<std::string> pinsReached(const vv::Geometry& g, const vv::Level& l) {
  std::vector<std::string> v;
  for (std::size_t n = 0; n < l.nets.size(); ++n) {
    for (const auto& e : l.nets[n].ends) {
      const vv::Pt p = e.block < 0 ? g.ports[e.pin] : g.pins[e.block][e.pin];
      const bool ok = std::any_of(g.segs.begin(), g.segs.end(), [&](const vv::Seg& s) { return s.net == static_cast<int>(n) && (s.a == p || s.b == p); });
      if (!ok) v.push_back("extremo " + str(p) + " de la red " + std::to_string(n) + " sin tramo");
    }
  }
  return v;
}

inline std::string join(const std::vector<std::string>& v) {
  std::string r;
  for (const auto& s : v) r += s + "\n";
  return r;
}

}
