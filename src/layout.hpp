#pragma once
#include "model.hpp"
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace vv {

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

struct Wire {
  std::vector<Pt> pts;
  std::string label;
  bool bus = false;
  bool marked = false;
  bool operator==(const Wire&) const = default;
};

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
  bool operator==(const Seg&) const = default;
};

struct Junction {
  Pt at;
  int net = -1;
  bool operator==(const Junction&) const = default;
};

struct Geometry {
  Rect frame;
  std::vector<Pt> ports;
  std::vector<Side> portSides;
  std::vector<Rect> boxes;
  std::vector<std::vector<Pt>> pins;
  std::vector<std::vector<Side>> pinSides;
  std::vector<Wire> wires;
  std::vector<Seg> segs;
  std::vector<Junction> junctions;
  std::vector<Label> labels;
  bool operator==(const Geometry&) const = default;
};

namespace geo {
constexpr int pitch = 16;
constexpr int pad = 8;
constexpr int header = 22;
constexpr int gapY = 32;
constexpr int channel = 64;
constexpr int track = 10;
constexpr int stub = 24;
constexpr int margin = 20;
constexpr int minBox = 80;
constexpr int bottomPitch = 6 * pitch;
}

Side sideOf(Dir d);
Geometry layout(const Level& l, const std::function<int(std::string_view)>& textWidth);

}
