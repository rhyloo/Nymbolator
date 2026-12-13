#include "xci.hpp"
#include "sort.hpp"
#include <algorithm>

namespace vv {
namespace {

struct Elem {
  std::string_view tag, body;
};

std::vector<Elem> elems(std::string_view s, std::string_view open, bool& truncated) {
  std::vector<Elem> out;
  for (std::size_t p = s.find(open); p != std::string_view::npos; p = s.find(open, p + open.size())) {
    const std::size_t gt = s.find('>', p);
    if (gt == std::string_view::npos) {
      truncated = true;
      break;
    }
    Elem e{s.substr(p, gt - p), {}};
    if (s[gt - 1] != '/') e.body = s.substr(gt + 1, std::min(s.find('<', gt), s.size()) - gt - 1);
    out.push_back(e);
  }
  return out;
}

std::string_view attr(std::string_view tag, std::string_view name) {
  const std::size_t k = tag.find(name);
  if (k == std::string_view::npos) return {};
  const std::size_t b = k + name.size();
  return tag.substr(b, tag.find('"', b) - b);
}

}

std::vector<Note> scanXci(std::string_view s, std::uint32_t file, std::vector<Ip>& out) {
  std::vector<Note> notes;
  bool truncated = false;
  const auto names = elems(s, "<spirit:instanceName>", truncated);
  const auto refs = elems(s, "<spirit:componentRef ", truncated);
  const auto vals = elems(s, "<spirit:configurableElementValue ", truncated);
  const auto infos = elems(s, "<xilinx:configElementInfo ", truncated);
  if (truncated) notes.push_back({0, "truncated XML"});
  if (names.empty()) {
    notes.push_back({0, "IP without instanceName"});
    return notes;
  }
  Ip ip;
  ip.file = file;
  ip.name = names[0].body;
  if (!refs.empty()) {
    ip.vendor = attr(refs[0].tag, " spirit:vendor=\"");
    ip.library = attr(refs[0].tag, " spirit:library=\"");
    ip.ipName = attr(refs[0].tag, " spirit:name=\"");
    ip.version = attr(refs[0].tag, " spirit:version=\"");
  }
  std::vector<std::string_view> user;
  for (const auto& i : infos)
    if (attr(i.tag, " xilinx:valueSource=\"") == "user") user.push_back(attr(i.tag, " xilinx:referenceId=\""));
  stableSort(user, std::less<>());
  constexpr std::string_view prefix = "PARAM_VALUE.";
  for (const auto& v : vals) {
    const std::string_view id = attr(v.tag, " spirit:referenceId=\"");
    if (id.starts_with(prefix) && std::binary_search(user.begin(), user.end(), id))
      ip.params.emplace_back(id.substr(prefix.size()), v.body);
  }
  out.push_back(std::move(ip));
  return notes;
}

}
