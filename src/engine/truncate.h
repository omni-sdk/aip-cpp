#pragma once

#include <vector>
#include "result.h"

namespace aip {
namespace engine {

// 结果截断，确保总大小不超 maxLimit
std::vector<Result> applyMaxLimit(const std::vector<Result>& results, int maxLimit);

} // namespace engine
} // namespace aip