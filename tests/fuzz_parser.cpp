#include "expr.hpp"
#include "fsm.hpp"
#include "parser.hpp"
#include "xci.hpp"
#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  vv::Ast ast;
  const std::string_view src(reinterpret_cast<const char*>(data), size);
  vv::parse(src, 0, ast);
  vv::eval(src, {{"n", 3}});
  const vv::Entity none;
  for (const auto& a : ast.archs) vv::machines(a, ast.entities.empty() ? none : ast.entities.front());
  std::vector<vv::Ip> ips;
  vv::scanXci(src, 0, ips);
  return 0;
}
