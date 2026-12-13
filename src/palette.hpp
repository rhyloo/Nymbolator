#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace vv::pal {

struct Theme {
  std::string name;
  std::uint32_t canvas, frame, blockFill, blockHead, blockBorder, blockText, pinText, ipFill, ipHead, ipBorder, ipText, groupBorder, groupText, bit, bus, warn, hi,
      hiText, keyword, comment, literal;
};

struct Pair {
  std::uint32_t fg;
  std::uint32_t bg;
  double min;
};

const std::vector<Theme>& builtins();
const Theme& current();
void use(const Theme& t);
constexpr std::size_t pairCount = 25;
std::array<Pair, pairCount> pairs(const Theme& t);
std::vector<Theme> load(const std::string& dir);
double luminance(std::uint32_t rgb);
double contrast(std::uint32_t a, std::uint32_t b);

}
