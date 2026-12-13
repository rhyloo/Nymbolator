#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace vv {

using Less = bool (*)(const void*, std::array<int, 2>);
std::vector<int> order(std::size_t n, Less less, const void* ctx);

template <class T, class L> void stableSort(std::vector<T>& v, L less) {
  struct Ctx {
    const std::vector<T>* v;
    const L* less;
  } c{&v, &less};
  const std::vector<int> idx = order(
      v.size(),
      [](const void* p, std::array<int, 2> ab) {
        const auto* x = static_cast<const Ctx*>(p);
        return (*x->less)((*x->v)[ab[0]], (*x->v)[ab[1]]);
      },
      &c);
  std::vector<T> out;
  out.reserve(v.size());
  for (const int i : idx) out.push_back(std::move(v[i]));
  v = std::move(out);
}

}
