#include "sort.hpp"
#include <algorithm>
#include <numeric>

namespace vv {

std::vector<int> order(std::size_t n, Less less, const void* ctx) {
  std::vector<int> idx(n);
  std::iota(idx.begin(), idx.end(), 0);
  std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return less(ctx, {a, b}); });
  return idx;
}

}
