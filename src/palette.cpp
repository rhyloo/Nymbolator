#include "palette.hpp"
#include "text.hpp"
#include <QDir>
#include <QSettings>
#include <algorithm>
#include <cmath>

namespace vv::pal {

namespace {
constexpr double knee = 0.03928;
constexpr double linDiv = 12.92;
constexpr double off = 0.055;
constexpr double gamma = 2.4;
constexpr double flare = 0.05;
constexpr double wr = 0.2126;
constexpr double wg = 0.7152;
constexpr double wb = 0.0722;
constexpr double full = 255.0;
constexpr unsigned byte = 0xFF;
constexpr unsigned rShift = 16;
constexpr unsigned gShift = 8;

double channel(std::uint32_t rgb, unsigned shift) {
  const double c = ((rgb >> shift) & byte) / full;
  return c <= knee ? c / linDiv : std::pow((c + off) / (1 + off), gamma);
}
}

const std::vector<Theme>& builtins() {
  static const std::vector<Theme> all{
      {"Claro", 0xF7F8FA, 0x2B3440, 0xFFFFFF, 0xE8EEF5, 0x5B6B7F, 0x1F2933, 0x4A5563, 0xF4EFE7, 0xEADFCC, 0x9C7A4D, 0x7A5A2E, 0x858FA2, 0x5F6B7B, 0x3D4B5C, 0x1F5AA6, 0xB05A00,
       0x11A090, 0x0B7A6E, 0x7A1FA2, 0x3D7A3D, 0xA14A00},
      {"Oscuro", 0x1E2228, 0xC9D1D9, 0x2A3038, 0x343C46, 0x8A96A3, 0xE6EDF3, 0xB8C2CC, 0x2F2A24, 0x3D352A, 0xC9A36A, 0xE3C48F, 0x7D8794, 0xA7B0BA, 0xA9B4C0, 0x58A6FF, 0xE07020,
       0x3FD0B5, 0x56E0C6, 0xFF7B72, 0x9AA3AD, 0xA5D6FF},
      {"Monokai", 0x272822, 0xF8F8F2, 0x3E3D32, 0x49483E, 0x90908A, 0xF8F8F2, 0xCFCFC2, 0x3B3426, 0x4A4030, 0xE6DB74, 0xE6DB74, 0x8A866F, 0xA6A28C, 0xCFCFC2, 0x66D9EF, 0xFD971F,
       0xB6F23E, 0xB6F23E, 0xFF85B0, 0xB5AF95, 0xE6DB74},
      {"KiCad", 0xF5F4EF, 0x840000, 0xFFFFC2, 0xF2EFA8, 0x840000, 0x1F1F1F, 0x00605E, 0xF4E9D8, 0xE9D9BC, 0x5C3D8F, 0x5C3D8F, 0x7A7A7A, 0x555555, 0x008400, 0x0000A0, 0x8A3A00,
       0xC000C0, 0xA000A0, 0x840000, 0x5A5A5A, 0x006400},
      {"KiCad oscuro", 0x101010, 0xC8C8C8, 0x24240E, 0x30301A, 0xC2C200, 0xF0F0E0, 0xC8C8A0, 0x241A2E, 0x32243F, 0xB48CE6, 0xC8A8F0, 0x8C8C8C, 0xB4B4B4, 0x00C800, 0x5A64F0,
       0xFF5A3C, 0xFFFF50, 0xFFFF78, 0x82B4FF, 0x9A9A9A, 0x50E050},
  };
  return all;
}

namespace {
Theme& active() {
  static Theme t = builtins().front();
  return t;
}
}

const Theme& current() { return active(); }

void use(const Theme& t) { active() = t; }

std::array<Pair, pairCount> pairs(const Theme& t) {
  constexpr double text = 4.5;
  constexpr double line = 3.0;
  return {{
      {t.blockText, t.blockFill, text}, {t.blockText, t.blockHead, text}, {t.blockText, t.ipFill, text}, {t.blockText, t.ipHead, text},
      {t.blockText, t.canvas, text},    {t.pinText, t.blockFill, text},   {t.pinText, t.ipFill, text},   {t.pinText, t.canvas, text},
      {t.frame, t.canvas, text},        {t.ipText, t.ipHead, text},       {t.groupText, t.canvas, text}, {t.hiText, t.canvas, text},
      {t.warn, t.canvas, text},         {t.bit, t.canvas, line},          {t.bus, t.canvas, line},       {t.warn, t.canvas, line},
      {t.hi, t.canvas, line},           {t.hi, t.blockFill, line},        {t.blockBorder, t.canvas, line}, {t.ipBorder, t.canvas, line},
      {t.groupBorder, t.canvas, line},  {t.frame, t.canvas, line},
      {t.keyword, t.blockFill, text},   {t.comment, t.blockFill, text},   {t.literal, t.blockFill, text},
  }};
}

std::vector<Theme> load(const std::string& dir) {
  constexpr std::array<std::pair<const char*, std::uint32_t Theme::*>, 21> roles{{{"canvas", &Theme::canvas},
                                                                               {"frame", &Theme::frame},
                                                                               {"blockFill", &Theme::blockFill},
                                                                               {"blockHead", &Theme::blockHead},
                                                                               {"blockBorder", &Theme::blockBorder},
                                                                               {"blockText", &Theme::blockText},
                                                                               {"pinText", &Theme::pinText},
                                                                               {"ipFill", &Theme::ipFill},
                                                                               {"ipHead", &Theme::ipHead},
                                                                               {"ipBorder", &Theme::ipBorder},
                                                                               {"ipText", &Theme::ipText},
                                                                               {"groupBorder", &Theme::groupBorder},
                                                                               {"groupText", &Theme::groupText},
                                                                               {"bit", &Theme::bit},
                                                                               {"bus", &Theme::bus},
                                                                               {"warn", &Theme::warn},
                                                                               {"hi", &Theme::hi},
                                                                               {"hiText", &Theme::hiText},
                                                                               {"keyword", &Theme::keyword},
                                                                               {"comment", &Theme::comment},
                                                                               {"literal", &Theme::literal}}};
  constexpr qsizetype hexLen = 7;
  constexpr int hexBase = 16;
  std::vector<Theme> out;
  for (const QFileInfo& fi : QDir(QString::fromStdString(dir)).entryInfoList({QStringLiteral("*.ini")}, QDir::Files, QDir::Name)) {
    const QSettings s(fi.filePath(), QSettings::IniFormat);
    const std::string base = s.value(QStringLiteral("base")).toString().toStdString();
    const auto& all = builtins();
    const auto it = std::find_if(all.begin(), all.end(), [&](const Theme& t) { return ci_equal(t.name, base); });
    Theme t = it == all.end() ? all.front() : *it;
    t.name = s.value(QStringLiteral("nombre"), fi.completeBaseName()).toString().toStdString();
    for (const auto& [key, field] : roles) {
      const QString v = s.value(QString::fromLatin1(key)).toString();
      const bool hex = v.size() == hexLen && v.front() == QLatin1Char('#') && std::all_of(v.begin() + 1, v.end(), [](QChar c) { return std::isxdigit(c.toLatin1()) != 0; });
      if (hex) t.*field = v.mid(1).toUInt(nullptr, hexBase);
    }
    out.push_back(std::move(t));
  }
  return out;
}

double luminance(std::uint32_t rgb) { return wr * channel(rgb, rShift) + wg * channel(rgb, gShift) + wb * channel(rgb, 0); }

double contrast(std::uint32_t a, std::uint32_t b) {
  const double la = luminance(a);
  const double lb = luminance(b);
  return (std::max(la, lb) + flare) / (std::min(la, lb) + flare);
}

}
