#include "loader.hpp"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>

namespace vv {
namespace {

namespace fs = std::filesystem;

enum class Kind : std::uint8_t { None, Vhdl, Xci };

Kind kind(const fs::path& p) {
  std::string e = p.extension().string();
  std::transform(e.begin(), e.end(), e.begin(), lower);
  if (e == ".vhd" || e == ".vhdl") return Kind::Vhdl;
  return e == ".xci" ? Kind::Xci : Kind::None;
}

bool ignored(const fs::path& p) {
  const std::string n = p.filename().string();
  return n == ".git" || n == ".Xil" || n == "work" || n.ends_with(".runs") || n.ends_with(".cache") || n.ends_with(".sim");
}

struct Found {
  std::string rel;
  fs::path path;
  Kind kind;
};

std::vector<Found> walk(const fs::path& root) {
  std::vector<Found> out;
  std::error_code ec;
  if (!fs::is_directory(root, ec)) {
    out.push_back({root.filename().string(), root, kind(root)});
    return out;
  }
  for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), e; it != e;
       it.increment(ec)) {
    if (it->is_directory(ec)) {
      if (ignored(it->path())) it.disable_recursion_pending();
    } else if (kind(it->path()) != Kind::None) {
      out.push_back({it->path().lexically_relative(root).generic_string(), it->path(), kind(it->path())});
    }
  }
  std::sort(out.begin(), out.end(), [](const Found& a, const Found& b) { return a.rel < b.rel; });
  return out;
}

std::size_t depth(const std::string& rel) { return static_cast<std::size_t>(std::count(rel.begin(), rel.end(), '/')); }

void unique(std::vector<SourceFile>& files, std::vector<Kind>& kinds) {
  std::map<std::string_view, std::size_t> best;
  std::vector<bool> keep(files.size(), true);
  for (std::size_t i = 0; i < files.size(); ++i) {
    const auto [it, fresh] = best.emplace(files[i].text, i);
    if (fresh) continue;
    const bool shallower = depth(files[i].path) < depth(files[it->second].path);
    keep[shallower ? it->second : i] = false;
    if (shallower) it->second = i;
  }
  std::size_t out = 0;
  for (std::size_t i = 0; i < files.size(); ++i) {
    if (!keep[i]) continue;
    std::swap(files[out], files[i]);
    kinds[out] = kinds[i];
    ++out;
  }
  files.resize(out);
  kinds.resize(out);
}

}

Project loadProject(const fs::path& root) {
  Project p;
  const auto found = walk(root);
  std::vector<Kind> kinds;
  p.files.reserve(found.size());
  for (const auto& f : found) {
    std::ifstream in(f.path, std::ios::binary);
    if (!in || f.kind == Kind::None) {
      p.diags.push_back(f.rel + ": no es un fichero VHDL legible");
      continue;
    }
    SourceFile s;
    s.path = f.rel;
    s.text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    p.files.push_back(std::move(s));
    p.files.back().lines = LineIndex(p.files.back().text);
    kinds.push_back(f.kind);
  }
  unique(p.files, kinds);
  if (std::count(kinds.begin(), kinds.end(), Kind::Vhdl) == 0) p.diags.emplace_back("no hay ficheros VHDL");
  for (std::uint32_t i = 0; i < p.files.size(); ++i) {
    const auto notes = kinds[i] == Kind::Vhdl ? parse(p.files[i].text, i, p.ast) : scanXci(p.files[i].text, i, p.ips);
    for (const auto& n : notes) p.diags.push_back(p.where(i, n.off) + ": " + n.msg);
  }
  return p;
}

}
