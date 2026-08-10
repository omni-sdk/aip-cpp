#pragma once

#include <string>
#include <vector>
#include <regex>

namespace aip {
namespace engine {

// 公用工具函数
bool isValidToken(const std::string& s, int minLen, int maxLen);
bool isValidID(const std::string& id);
bool isValidHash(const std::string& hash);

// 基础编码支持声明
std::string decodeBytes(const std::string& raw, const std::string& encoding);
std::string encodeBytes(const std::string& utf8, const std::string& encoding);

} // namespace engine
} // namespace aip