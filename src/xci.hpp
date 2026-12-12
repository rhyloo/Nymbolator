#pragma once
#include "parser.hpp"
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace vv {

struct Ip {
  std::string_view name, vendor, library, ipName, version;
  std::vector<std::pair<std::string_view, std::string_view>> params;
  std::uint32_t file = 0;
};

std::vector<Note> scanXci(std::string_view src, std::uint32_t file, std::vector<Ip>& out);

}
