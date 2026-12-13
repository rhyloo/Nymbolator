#pragma once
#include "expr.hpp"
#include "fsm.hpp"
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
  Env env;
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
  Env consts;

  [[nodiscard]] int find(std::string_view name) const;
  [[nodiscard]] int defaultArch(int ent) const { return archs[ent].empty() ? -1 : archs[ent].back(); }
  [[nodiscard]] Bind root(int ent) const;
};

enum class BlockKind : std::uint8_t { Inst, BlackBox, Group, Logic };
enum class AssocKind : std::uint8_t { Resolved, Partial, Open, Expr };

struct Pin {
  std::string_view name;
  Dir dir = Dir::Unknown;
  bool bus = false;
  std::string width;
};

struct Block {
  BlockKind kind = BlockKind::Inst;
  std::string label;
  std::vector<Pin> pins;
  int parent = -1;
  const Instance* inst = nullptr;
  const Logic* logic = nullptr;
  Bind bind;
  bool fsm = false;
  bool hidden = false;
  [[nodiscard]] bool enterable() const { return bind.arch >= 0; }
  [[nodiscard]] std::string name() const;
};

struct End {
  int block = -1;
  int pin = 0;
  AssocKind kind = AssocKind::Resolved;
  std::string_view text;
};

struct Net {
  std::string_view name;
  std::vector<End> ends;
};

struct Level {
  int ent = -1;
  int arch = -1;
  std::vector<Pin> ports;
  std::vector<Block> blocks;
  std::vector<Net> nets;
  std::vector<std::string> diags;
};

void collect(const std::vector<Stmt>& body, std::vector<const Instance*>& out);
Design elaborate(const Project& p);
std::string bracket(std::string_view range, const Env& env = {});
std::string slice(std::string_view actual);
Pin pinOf(const Port& p, const Env& env = {});
AssocKind classify(std::string_view actual, const std::vector<std::string_view>& visible, std::string_view& net);
Level buildLevel(const Design& d, const Bind& b);

struct Hop {
  std::string where;
  std::string_view net;
};

std::vector<Hop> trace(const Design& d, const Bind& b, std::string_view net, const std::string& where);
Level stateLevel(const Fsm& m, const Level& parent);
Level fold(const Level& l, const std::vector<bool>& open);

}
