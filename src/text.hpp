#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

namespace vv {

constexpr char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

inline bool extended(std::string_view a) { return !a.empty() && a.front() == '\\'; }

[[gnu::noinline]] inline bool ci_equal(std::string_view a, std::string_view b) {
  if (extended(a) || extended(b)) return a == b;
  return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) { return lower(x) == lower(y); });
}

[[gnu::noinline]] inline bool ci_less(std::string_view a, std::string_view b) {
  if (extended(a) || extended(b)) return a < b;
  return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
                                      [](char x, char y) { return lower(x) < lower(y); });
}

class LineIndex {
public:
  explicit LineIndex(std::string_view text) {
    starts_.push_back(0);
    for (std::size_t i = 0; i < text.size(); ++i)
      if (text[i] == '\n') starts_.push_back(static_cast<std::uint32_t>(i + 1));
  }
  [[nodiscard]] std::uint32_t line(std::uint32_t off) const {
    return static_cast<std::uint32_t>(std::upper_bound(starts_.begin(), starts_.end(), off) - starts_.begin());
  }

private:
  std::vector<std::uint32_t> starts_;
};

}
