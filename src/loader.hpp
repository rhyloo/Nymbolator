#pragma once
#include "parser.hpp"
#include "text.hpp"
#include "xci.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace vv {

struct SourceFile {
  std::string path, text;
  LineIndex lines{{}};
};

struct Project {
  std::vector<SourceFile> files;
  Ast ast;
  std::vector<Ip> ips;
  std::vector<std::string> diags;

  [[nodiscard]] std::string where(std::uint32_t file, std::uint32_t off) const {
    return files[file].path + ":" + std::to_string(files[file].lines.line(off));
  }
};

Project loadProject(const std::filesystem::path& root);

}
