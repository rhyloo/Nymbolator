#include "parser.hpp"
#include "xci.hpp"
#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  vv::Ast ast;
  const std::string_view src(reinterpret_cast<const char*>(data), size);
  vv::parse(src, 0, ast);
  std::vector<vv::Ip> ips;
  vv::scanXci(src, 0, ips);
  return 0;
}
