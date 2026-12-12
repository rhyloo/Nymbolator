#include "parser.hpp"
#include <cstddef>
#include <cstdint>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  vv::Ast ast;
  vv::parse(std::string_view(reinterpret_cast<const char*>(data), size), 0, ast);
  return 0;
}
