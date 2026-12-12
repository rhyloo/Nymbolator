#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vv {

enum class Dir : std::uint8_t { In, Out, Inout, Buffer, Unknown };

struct Port {
  std::string_view name, type, range, def;
  Dir dir = Dir::In;
  bool bus = false;
  std::uint32_t width = 0;
  std::uint32_t off = 0;
};

struct Entity {
  std::string_view name;
  std::vector<Port> generics, ports;
  std::uint32_t file = 0;
  std::uint32_t off = 0;
};

struct Note {
  std::uint32_t off;
  std::string msg;
};

struct Ast {
  std::vector<Entity> entities;
};

std::vector<Note> parse(std::string_view src, std::uint32_t file, Ast& ast);

}
