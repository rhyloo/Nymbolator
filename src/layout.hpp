#pragma once
#include "model.hpp"
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace vv {

struct TextMetrics {
  std::function<int(std::string_view)> width;
  int height = 0;
};

struct Pt {
  int x = 0, y = 0;
  bool operator==(const Pt&) const = default;
};

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
  bool operator==(const Rect&) const = default;
  [[nodiscard]] bool contains(Pt p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
};

enum class Side : std::uint8_t { Left, Right, Bottom };

enum class LabelKind : std::uint8_t { Instance, Entity, Ip, Pin, Port, Net, Slice, Stub, Group };

struct Label {
  Rect r;
  std::string text;
  LabelKind kind = LabelKind::Pin;
  int net = -1;
  bool operator==(const Label&) const = default;
};

struct Seg {
  Pt a, b;
  int net = -1;
  bool bus = false;
  bool marked = false;
  bool cross = false;
  bool tick = false;
  bool operator==(const Seg&) const = default;
};

struct Junction {
  Pt at;
  int net = -1;
  bool operator==(const Junction&) const = default;
};

struct Geometry {
  Rect frame;
  int title = 0;
  std::vector<Pt> ports;
  std::vector<Side> portSides;
  std::vector<Rect> boxes;
  std::vector<std::vector<Pt>> pins;
  std::vector<std::vector<Side>> pinSides;
  std::vector<Seg> segs;
  std::vector<Junction> junctions;
  std::vector<Label> labels;
  bool operator==(const Geometry&) const = default;
};

namespace geo {
constexpr int pad = 8;
constexpr int marker = 5;
constexpr int gap = 4;
constexpr int lineGap = 2;
}

Side sideOf(Dir d);
Side portSide(Dir d);
std::string pinText(const Pin& p);
bool global(const Net& n);
Geometry layout(const Level& l, const TextMetrics& tm, bool wires = false);

}
