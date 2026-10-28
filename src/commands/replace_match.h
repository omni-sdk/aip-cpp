#pragma once

#include <string>

namespace aip {
namespace commands {

// matchResult 匹配结果（与 Go 版 replace_match.go 对齐）
struct MatchResult {
    bool matched = false;
    int count = 0;
    std::string diagnostic;
    std::string replacedStr;
};

// smartMatch 智能匹配：先精确匹配，失败后尝试 CRLF/LF 归一化匹配，
// 再尝试模糊匹配（忽略每行首尾空白），仍失败则生成诊断信息。
MatchResult smartMatch(const std::string& content, const std::string& raw, const std::string& to);

} // namespace commands
} // namespace aip