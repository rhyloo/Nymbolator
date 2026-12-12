#pragma once
#include <cstdint>
#include <string_view>
#include <vector>

namespace vv {

enum class Tok : std::uint8_t { Id, Char, Str, Num, Delim, End };

struct Token {
  Tok kind;
  std::string_view text;
  std::uint32_t off;
};

struct LexError {
  std::uint32_t off;
  std::string_view msg;
};

std::vector<Token> lex(std::string_view src, std::vector<LexError>& errs);

}
