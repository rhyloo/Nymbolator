#pragma once
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace vv {

using Env = std::vector<std::pair<std::string_view, long long>>;

std::optional<long long> eval(std::string_view text, const Env& env);

}
