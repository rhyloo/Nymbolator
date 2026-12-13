#include "palette.hpp"
#include <algorithm>
#include <cmath>

namespace vv::pal {

namespace {
constexpr double knee = 0.03928;
constexpr double linDiv = 12.92;
constexpr double off = 0.055;
constexpr double gamma = 2.4;
constexpr double flare = 0.05;
constexpr double wr = 0.2126;
constexpr double wg = 0.7152;
constexpr double wb = 0.0722;
constexpr double full = 255.0;
constexpr unsigned byte = 0xFF;
constexpr unsigned rShift = 16;
constexpr unsigned gShift = 8;

double channel(std::uint32_t rgb, unsigned shift) {
  const double c = ((rgb >> shift) & byte) / full;
  return c <= knee ? c / linDiv : std::pow((c + off) / (1 + off), gamma);
}
}

double luminance(std::uint32_t rgb) { return wr * channel(rgb, rShift) + wg * channel(rgb, gShift) + wb * channel(rgb, 0); }

double contrast(std::uint32_t a, std::uint32_t b) {
  const double la = luminance(a);
  const double lb = luminance(b);
  return (std::max(la, lb) + flare) / (std::min(la, lb) + flare);
}

}
