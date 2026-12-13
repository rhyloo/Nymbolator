#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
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

struct Enum {
  std::string_view name;
  std::vector<std::string_view> lits;
};

struct Entity {
  std::string_view name;
  std::vector<Port> generics, ports;
  std::vector<Enum> enums;
  std::uint32_t file = 0;
  std::uint32_t off = 0;
};

struct Assoc {
  std::string_view formal, actual;
};

struct Instance {
  std::string_view label, target, lib, arch;
  bool viaComponent = false;
  std::vector<Assoc> generics, ports;
  std::uint32_t id = 0;
  std::uint32_t off = 0;
};

enum class GenKind : std::uint8_t { None, For, If, Case, Block };

enum class LogicKind : std::uint8_t { Process, Assign };

struct Logic {
  LogicKind kind = LogicKind::Process;
  std::string_view label;
  std::vector<std::string_view> reads, writes, cases;
  std::string_view body;
  std::uint32_t off = 0;
};

struct Stmt {
  GenKind gen = GenKind::None;
  Instance inst;
  std::string_view header;
  std::vector<Stmt> body;
  std::vector<Logic> logic;
};

struct Component {
  std::string_view name;
  std::vector<Port> generics, ports;
  std::uint32_t off = 0;
};

struct Arch {
  std::string_view name, entity;
  std::vector<Component> comps;
  std::vector<Port> sigs, consts;
  std::vector<std::pair<std::string_view, std::string_view>> aliases;
  std::vector<Enum> enums;
  std::vector<Stmt> body;
  std::vector<Logic> logic;
  std::uint32_t file = 0;
  std::uint32_t off = 0;
};

struct Note {
  std::uint32_t off;
  std::string msg;
};

struct Ast {
  std::vector<Entity> entities;
  std::vector<Arch> archs;
  std::vector<Port> consts;
  std::uint32_t instances = 0;
};

std::vector<Note> parse(std::string_view src, std::uint32_t file, Ast& ast);

}
