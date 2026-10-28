#pragma once

#include <string>

namespace aip {
namespace commands {

// 内容提取模式（与 Go 版 fetch 的 mode 参数对齐）
std::string fetchExtractText(const std::string& body);       // text
std::string fetchExtractLinks(const std::string& body);      // links（默认）
std::string fetchExtractHtml(const std::string& body);       // html
std::string fetchExtractJson(const std::string& body);       // json
std::string fetchExtractStructured(const std::string& body); // structured
std::string fetchExtractMarkdown(const std::string& body);   // markdown
std::string fetchExtractTable(const std::string& body);      // table
std::string fetchExtractMeta(const std::string& body);       // meta

} // namespace commands
} // namespace aip