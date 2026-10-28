#pragma once

#include <string>
#include <utility>
#include <vector>

namespace aip {
namespace engine {

// 从任意文本中提取 AIP 指令，返回指令原文列表和剩余文本。
// 指令可以独占一行，也可以与普通文本混合在同一行。
// 哨兵模式（多行）指令会被整体提取，并校验结束 sentry 与起始 sentry 一致。
// 注意：单行参数模式下，若同一行参数后还有普通文本且无分隔符，无法自动分离，
// 会被视为参数的一部分，这是协议固有的歧义限制。
std::pair<std::vector<std::string>, std::string> ExtractCommands(const std::string& input);

} // namespace engine
} // namespace aip