#include "lexer.hpp"
#include "text.hpp"
#include <algorithm>
#include <array>

namespace vv {
namespace {

bool digit(char c) { return c >= '0' && c <= '9'; }
bool alpha(char c) {
  const char l = lower(c);
  return l >= 'a' && l <= 'z';
}
bool word(char c) { return alpha(c) || digit(c) || c == '_'; }

std::size_t closing(std::string_view s, std::size_t qpos) {
  const char q = s[qpos];
  const std::array<char, 2> stops{q, '\n'};
  for (std::size_t j = qpos + 1;; j += 2) {
    j = s.find_first_of(std::string_view(stops.data(), stops.size()), j);
    if (j == std::string_view::npos || s[j] == '\n') return std::string_view::npos;
    if (j + 1 >= s.size() || s[j + 1] != q) return j + 1;
  }
}

constexpr std::array<std::string_view, 16> compound{"?/=", "?<=", "?>=", "=>", "**", ":=", "/=", ">=",
                                                    "<=",  "<>",  "??",  "?=", "?<", "?>", "<<", ">>"};
constexpr std::string_view single = "&'()*+,-./:;<=>|[]?@^`!";

}

std::vector<Token> lex(std::string_view s, std::vector<LexError>& errs) {
  std::vector<Token> out;
  const std::size_t n = s.size();
  std::size_t i = 0;
  const auto at = [&](std::size_t k) { return k < n ? s[k] : '\0'; };
  const auto push = [&](Tok k, std::size_t b) { out.push_back({k, s.substr(b, i - b), static_cast<std::uint32_t>(b)}); };
  const auto quoted = [&](std::size_t b) {
    const Tok k = s[i] == '\\' ? Tok::Id : Tok::Str;
    const std::size_t e = closing(s, i);
    if (e == std::string_view::npos) {
      errs.push_back({static_cast<std::uint32_t>(b), "literal sin cerrar"});
      i = std::min(s.find('\n', b), n);
      return;
    }
    i = e;
    push(k, b);
  };
  while (i < n) {
    const char c = s[i];
    const std::size_t b = i;
    if (static_cast<unsigned char>(c) <= ' ') {
      ++i;
    } else if (c == '-' && at(i + 1) == '-') {
      i = std::min(s.find('\n', i), n);
    } else if (c == '/' && at(i + 1) == '*') {
      const std::size_t e = s.find("*/", i + 2);
      if (e == std::string_view::npos) errs.push_back({static_cast<std::uint32_t>(b), "comentario sin cerrar"});
      i = std::min(e, n - 2) + 2;
    } else if (alpha(c)) {
      while (word(at(i))) ++i;
      if (at(i) == '"') {
        quoted(b);
      } else {
        push(Tok::Id, b);
      }
    } else if (c == '\\' || c == '"') {
      quoted(b);
    } else if (digit(c)) {
      while (word(at(i))) ++i;
      if (at(i) == '#') i = std::min(s.find('#', i + 1), n - 1) + 1;
      if (at(i) == '.' && digit(at(i + 1))) ++i;
      while (word(at(i)) || ((at(i) == '-' || at(i) == '+') && lower(s[i - 1]) == 'e' && digit(at(i + 1)))) ++i;
      if (at(i) == '"') {
        quoted(b);
      } else {
        push(Tok::Num, b);
      }
    } else if (c == '\'' && at(i + 2) == '\'' && (out.empty() || (out.back().kind != Tok::Id && out.back().text != ")"))) {
      i += 3;
      push(Tok::Char, b);
    } else {
      const auto* d = std::find_if(compound.begin(), compound.end(), [&](std::string_view x) { return s.substr(i).starts_with(x); });
      const std::size_t len = d != compound.end() ? d->size() : static_cast<std::size_t>(single.find(c) != std::string_view::npos);
      if (len == 0) errs.push_back({static_cast<std::uint32_t>(b), "carácter no válido"});
      i += std::max<std::size_t>(len, 1);
      if (len != 0) push(Tok::Delim, b);
    }
  }
  out.push_back({Tok::End, s.substr(n), static_cast<std::uint32_t>(n)});
  return out;
}

}
