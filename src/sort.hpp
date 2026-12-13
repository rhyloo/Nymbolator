#pragma once
#include <cstddef>
#include <functional>
#include <vector>

namespace vv {

std::vector<int> order(std::size_t n, const std::function<bool(int, int)>& less);

template <class T, class Less> void stableSort(std::vector<T>& v, Less less) {
  const std::vector<int> idx = order(v.size(), [&](int a, int b) { return less(v[a], v[b]); });
  std::vector<T> out;
  out.reserve(v.size());
  for (const int i : idx) out.push_back(std::move(v[i]));
  v = std::move(out);
}

}
