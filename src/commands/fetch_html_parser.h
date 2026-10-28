#pragma once

#include <string>
#include <vector>

namespace aip {
namespace commands {

// HtmlNode 简易 HTML 节点，仅保留提取所需字段。
struct HtmlNode {
    bool isText = false;
    std::string tag;                 // 元素标签名（小写）
    std::string text;                // 文本节点内容
    std::vector<std::pair<std::string, std::string>> attrs;
    std::vector<HtmlNode> children;
    std::string parentTag;           // 父元素标签名，便于判断链接内文本

    std::string attr(const std::string& name) const {
        for (const auto& kv : attrs) {
            if (kv.first == name) return kv.second;
        }
        return "";
    }
};

// parseHtml 将 HTML 文本解析为简易节点树。
// 不追求完整 HTML5 规范，只保证常见网页的标签嵌套与文本提取可用。
HtmlNode parseHtml(const std::string& html);

// htmlEscape 将文本中的 HTML 实体与特殊字符还原/转义。
std::string unescapeHtml(const std::string& s);

} // namespace commands
} // namespace aip