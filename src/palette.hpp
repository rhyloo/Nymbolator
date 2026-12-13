#pragma once
#include <array>
#include <cstdint>

namespace vv::pal {

constexpr std::uint32_t canvas = 0xF7F8FA;
constexpr std::uint32_t frame = 0x2B3440;
constexpr std::uint32_t blockFill = 0xFFFFFF;
constexpr std::uint32_t blockHead = 0xE8EEF5;
constexpr std::uint32_t blockBorder = 0x5B6B7F;
constexpr std::uint32_t blockText = 0x1F2933;
constexpr std::uint32_t pinText = 0x4A5563;
constexpr std::uint32_t ipFill = 0xF4EFE7;
constexpr std::uint32_t ipHead = 0xEADFCC;
constexpr std::uint32_t ipBorder = 0x9C7A4D;
constexpr std::uint32_t ipText = 0x7A5A2E;
constexpr std::uint32_t groupBorder = 0x858FA2;
constexpr std::uint32_t groupText = 0x5F6B7B;
constexpr std::uint32_t bit = 0x3D4B5C;
constexpr std::uint32_t bus = 0x1F5AA6;
constexpr std::uint32_t warn = 0xB05A00;
constexpr std::uint32_t hi = 0x11A090;
constexpr std::uint32_t hiText = 0x0B7A6E;

struct Pair {
  std::uint32_t fg;
  std::uint32_t bg;
  double min;
};

constexpr double textMin = 4.5;
constexpr double lineMin = 3.0;

constexpr std::array<Pair, 22> pairs{{
    {blockText, blockFill, textMin}, {blockText, blockHead, textMin}, {blockText, ipFill, textMin}, {blockText, ipHead, textMin},
    {blockText, canvas, textMin},    {pinText, blockFill, textMin},   {pinText, ipFill, textMin},   {pinText, canvas, textMin},
    {frame, canvas, textMin},        {ipText, ipHead, textMin},       {groupText, canvas, textMin}, {hiText, canvas, textMin},
    {warn, canvas, textMin},         {bit, canvas, lineMin},          {bus, canvas, lineMin},       {warn, canvas, lineMin},
    {hi, canvas, lineMin},           {hi, blockFill, lineMin},        {blockBorder, canvas, lineMin}, {ipBorder, canvas, lineMin},
    {groupBorder, canvas, lineMin},  {frame, canvas, lineMin},
}};

double luminance(std::uint32_t rgb);
double contrast(std::uint32_t a, std::uint32_t b);

}
