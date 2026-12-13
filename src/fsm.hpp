#pragma once
#include "parser.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace vv {

struct Trans {
  std::string_view from, to;
  std::string cond;
};

struct Fsm {
  std::string_view sig, type, init;
  std::vector<std::string_view> states;
  std::vector<Trans> trans;
};

std::vector<std::string_view> stateTypes(const Arch& a, const Entity& e);
std::vector<Fsm> machines(const Arch& a, const Entity& e);

}
