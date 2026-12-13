#include "loader.hpp"
#include "sort.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <map>

namespace vv {
namespace {

enum class Kind : std::uint8_t { None, Vhdl, Xci };

Kind kind(const std::string& name) {
  const auto dot = name.rfind('.');
  std::string e = dot == std::string::npos || dot == 0 ? std::string() : name.substr(dot);
  std::transform(e.begin(), e.end(), e.begin(), lower);
  if (e == ".vhd" || e == ".vhdl") return Kind::Vhdl;
  return e == ".xci" ? Kind::Xci : Kind::None;
}

bool ignored(const std::string& n) {
  return n == ".git" || n == ".Xil" || n == "work" || n.ends_with(".runs") || n.ends_with(".cache") || n.ends_with(".sim");
}

struct Found {
  std::string rel;
  QString path;
  Kind kind;
};

void scan(const QDir& root, const QString& dir, std::vector<Found>& out) {
  for (const QFileInfo& fi : QDir(dir).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
    const std::string name = fi.fileName().toStdString();
    if (fi.isDir()) {
      if (!fi.isSymLink() && !ignored(name)) scan(root, fi.filePath(), out);
    } else if (kind(name) != Kind::None) {
      out.push_back({root.relativeFilePath(fi.filePath()).toStdString(), fi.filePath(), kind(name)});
    }
  }
}

std::vector<Found> walk(const QString& root) {
  std::vector<Found> out;
  const QFileInfo info(root);
  if (!info.isDir()) {
    const std::string name = info.fileName().toStdString();
    out.push_back({name, root, kind(name)});
    return out;
  }
  scan(QDir(root), root, out);
  stableSort(out, [](const Found& a, const Found& b) { return a.rel < b.rel; });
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

Project loadProject(const std::filesystem::path& root) {
  Project p;
  const auto found = walk(QString::fromStdString(root.string()));
  std::vector<Kind> kinds;
  p.files.reserve(found.size());
  for (const auto& f : found) {
    QFile in(f.path);
    if (f.kind == Kind::None || !in.open(QIODevice::ReadOnly)) {
      p.diags.push_back(f.rel + ": no es un fichero VHDL legible");
      continue;
    }
    const QByteArray bytes = in.readAll();
    SourceFile s;
    s.path = f.rel;
    s.text.assign(bytes.constData(), static_cast<std::size_t>(bytes.size()));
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
