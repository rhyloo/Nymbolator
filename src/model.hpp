#pragma once
#include "loader.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace vv {

struct Bind {
  int ent = -1;
  int arch = -1;
  const Component* comp = nullptr;
  const Ip* ip = nullptr;
};

struct Design {
  const Project* p = nullptr;
  std::vector<int> byName;
  std::vector<std::vector<int>> archs;
  std::vector<Bind> binds;
  std::vector<int> subtree;
  std::vector<int> proposed, testbenches, tied;
  int top = -1;
  std::vector<std::string> diags;

  [[nodiscard]] int find(std::string_view name) const;
  [[nodiscard]] int defaultArch(int ent) const { return archs[ent].empty() ? -1 : archs[ent].back(); }
};

void collect(const std::vector<Stmt>& body, std::vector<const Instance*>& out);
Design elaborate(const Project& p);

}
