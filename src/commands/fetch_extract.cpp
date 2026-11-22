#include "commands/fetch_extract.h"
#include "commands/fetch_html_parser.h"

#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace aip {
namespace commands {

namespace {

bool isSkipTag(const std::string& tag) {
    static const std::set<std::string> kSkip = {
        "script", "style", "noscript", "template", "svg", "canvas"
    };
    return kSkip.count(tag) > 0;
}

bool isBlockTag(const std::string& tag) {
    static const std::set<std::string> kBlock = {
        "address", "article", "aside", "blockquote", "div", "dl", "fieldset",
        "figcaption", "figure", "footer", "form", "h1", "h2", "h3", "h4", "h5",
        "h6", "header", "hr", "li", "main", "nav", "ol", "p", "pre", "section",
        "table", "tr", "ul", "br"
    };
    return kBlock.count(tag) > 0;
}

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

void collectText(const HtmlNode& node, std::string& out) {
    if (node.isText) {
        out += node.text;
        return;
    }
    if (isSkipTag(node.tag)) return;
    for (const auto& child : node.children) collectText(child, out);
}

std::string nodeText(const HtmlNode& node) {
    std::string out;
    collectText(node, out);
    return out;
}

std::string collapseSpaces(const std::string& s) {
    std::string out;
    bool lastSpace = false;
    for (char c : s) {
        if (c == ' ' || c == '\t' || c == '\r') {
            if (!lastSpace) { out.push_back(' '); lastSpace = true; }
        } else if (c == '\n') {
            out.push_back('\n');
            lastSpace = false;
        } else {
            out.push_back(c);
            lastSpace = false;
        }
    }
    return trimSpace(out);
}

std::string basenameOf(const std::string& path) {
    size_t pos = path.find_last_of("/\\");
    if (pos == std::string::npos) return path;
    return path.substr(pos + 1);
}

std::string mediaSrc(const HtmlNode& node) {
    std::string src = node.attr("src");
    if (!src.empty()) return src;
    for (const auto& child : node.children) {
        if (!child.isText && child.tag == "source") {
            std::string s = child.attr("src");
            if (!s.empty()) return s;
        }
    }
    return "";
}

} // namespace

std::string fetchExtractText(const std::string& body) {
    HtmlNode root = parseHtml(body);
    std::string out;
    collectText(root, out);
    return collapseSpaces(out);
}

std::string fetchExtractLinks(const std::string& body) {
    HtmlNode root = parseHtml(body);
    std::string out;

    std::function<void(const HtmlNode&)> walk = [&](const HtmlNode& node) {
        if (node.isText) {
            if (node.parentTag != "a") {
                std::string t = trimSpace(node.text);
                if (!t.empty()) {
                    if (!out.empty() && out.back() != '\n') out += " ";
                    out += t;
                }
            }
            return;
        }

        if (isSkipTag(node.tag)) return;

        if (node.tag == "img") {
            std::string src = node.attr("src");
            std::string alt = trimSpace(node.attr("alt"));
            if (alt.empty()) alt = basenameOf(src);
            if (alt.empty()) alt = "图片";
            if (!src.empty()) {
                if (!out.empty() && out.back() != '\n') out += "\n";
                out += "![" + alt + "](" + src + ")";
            }
            return;
        }

        if (node.tag == "video") {
            std::string src = mediaSrc(node);
            std::string desc = trimSpace(node.attr("title"));
            if (desc.empty()) desc = "视频";
            if (!src.empty()) {
                if (!out.empty() && out.back() != '\n') out += "\n";
                out += "[视频: " + desc + "](" + src + ")";
            }
            return;
        }

        if (node.tag == "audio") {
            std::string src = mediaSrc(node);
            std::string desc = trimSpace(node.attr("title"));
            if (desc.empty()) desc = "音频";
            if (!src.empty()) {
                if (!out.empty() && out.back() != '\n') out += "\n";
                out += "[音频: " + desc + "](" + src + ")";
            }
            return;
        }

        if (node.tag == "iframe") {
            std::string src = node.attr("src");
            std::string desc = trimSpace(node.attr("title"));
            if (desc.empty()) desc = "嵌入内容";
            if (!src.empty()) {
                if (!out.empty() && out.back() != '\n') out += "\n";
                out += "[嵌入: " + desc + "](" + src + ")";
            }
            return;
        }

        if (node.tag == "embed") {
            std::string src = node.attr("src");
            if (!src.empty()) {
                if (!out.empty() && out.back() != '\n') out += "\n";
                out += "[嵌入内容](" + src + ")";
            }
            return;
        }

        if (node.tag == "object") {
            std::string data = node.attr("data");
            std::string typ = node.attr("type");
            std::string desc = typ.empty() ? "对象" : typ;
            if (!data.empty()) {
                if (!out.empty() && out.back() != '\n') out += "\n";
                out += "[对象: " + desc + "](" + data + ")";
            }
            return;
        }

        if (node.tag == "a") {
            std::string href = node.attr("href");
            std::string text = trimSpace(nodeText(node));
            if (!href.empty() && !text.empty() &&
                href.rfind("javascript:", 0) != 0) {
                if (!out.empty() && out.back() != '\n') out += " ";
                out += "[" + text + "](" + href + ")";
            }
            return;
        }

        for (const auto& child : node.children) walk(child);

        if (isBlockTag(node.tag)) {
            if (!out.empty() && out.back() != '\n') out += "\n";
        }
    };

    walk(root);

    std::string result;
    int newlineRun = 0;
    for (char c : out) {
        if (c == '\n') {
            ++newlineRun;
            if (newlineRun <= 2) result.push_back(c);
        } else {
            newlineRun = 0;
            result.push_back(c);
        }
    }
    return trimSpace(result);
}

std::string fetchExtractHtml(const std::string& body) { return body; }

std::string fetchExtractJson(const std::string& body) { return body; }

std::string fetchExtractStructured(const std::string& body) {
    HtmlNode root = parseHtml(body);
    std::string out;

    std::function<void(const HtmlNode&)> walk = [&](const HtmlNode& node) {
        if (node.isText) return;
        if (isSkipTag(node.tag)) return;

        if (node.tag == "title") {
            std::string t = trimSpace(nodeText(node));
            if (!t.empty()) out += "# " + t + "\n\n";
            return;
        }
        if (node.tag == "h1" || node.tag == "h2" || node.tag == "h3") {
            std::string t = trimSpace(nodeText(node));
            if (!t.empty()) out += "## " + t + "\n\n";
            return;
        }
        if (node.tag == "p") {
            std::string t = trimSpace(nodeText(node));
            if (!t.empty()) out += t + "\n\n";
            return;
        }
        if (node.tag == "a") {
            std::string href = node.attr("href");
            std::string t = trimSpace(nodeText(node));
            if (!href.empty() && !t.empty() && href.rfind("javascript:", 0) != 0) {
                out += "- [" + t + "](" + href + ")\n";
            }
            return;
        }

        for (const auto& child : node.children) walk(child);
    };

    walk(root);
    return trimSpace(out);
}

std::string fetchExtractMarkdown(const std::string& body) {
    HtmlNode root = parseHtml(body);
    std::string out;

    std::function<void(const HtmlNode&)> walk = [&](const HtmlNode& node) {
        if (node.isText) {
            std::string t = trimSpace(node.text);
            if (!t.empty()) out += t + " ";
            return;
        }
        if (isSkipTag(node.tag)) return;

        if (node.tag == "h1") { out += "\n# " + trimSpace(nodeText(node)) + "\n\n"; return; }
        if (node.tag == "h2") { out += "\n## " + trimSpace(nodeText(node)) + "\n\n"; return; }
        if (node.tag == "h3") { out += "\n### " + trimSpace(nodeText(node)) + "\n\n"; return; }
        if (node.tag == "h4") { out += "\n#### " + trimSpace(nodeText(node)) + "\n\n"; return; }
        if (node.tag == "p") { out += "\n" + trimSpace(nodeText(node)) + "\n\n"; return; }
        if (node.tag == "br") { out += "\n"; return; }
        if (node.tag == "hr") { out += "\n---\n\n"; return; }
        if (node.tag == "li") { out += "- " + trimSpace(nodeText(node)) + "\n"; return; }
        if (node.tag == "a") {
            std::string href = node.attr("href");
            std::string t = trimSpace(nodeText(node));
            if (!href.empty() && !t.empty()) out += "[" + t + "](" + href + ")";
            else out += t;
            return;
        }
        if (node.tag == "img") {
            std::string src = node.attr("src");
            std::string alt = trimSpace(node.attr("alt"));
            if (!src.empty()) out += "![" + alt + "](" + src + ")";
            return;
        }
        if (node.tag == "strong" || node.tag == "b") {
            std::string t = trimSpace(nodeText(node));
            if (!t.empty()) out += "**" + t + "**";
            return;
        }
        if (node.tag == "em" || node.tag == "i") {
            std::string t = trimSpace(nodeText(node));
            if (!t.empty()) out += "*" + t + "*";
            return;
        }
        if (node.tag == "code") {
            std::string t = nodeText(node);
            if (!t.empty()) out += "`" + t + "`";
            return;
        }

        for (const auto& child : node.children) walk(child);

        if (isBlockTag(node.tag)) out += "\n";
    };

    walk(root);

    std::string result;
    bool lastSpace = false;
    int newlineRun = 0;
    for (char c : out) {
        if (c == '\n') {
            ++newlineRun;
            if (newlineRun <= 2) result.push_back(c);
            lastSpace = false;
        } else if (c == ' ') {
            if (!lastSpace) { result.push_back(c); lastSpace = true; }
            newlineRun = 0;
        } else {
            result.push_back(c);
            lastSpace = false;
            newlineRun = 0;
        }
    }
    return trimSpace(result);
}

std::string fetchExtractTable(const std::string& body) {
    HtmlNode root = parseHtml(body);
    std::string out;

    std::function<void(const HtmlNode&)> walk = [&](const HtmlNode& node) {
        if (node.isText) return;
        if (isSkipTag(node.tag)) return;

        if (node.tag == "table") {
            std::function<void(const HtmlNode&)> walkRows = [&](const HtmlNode& n) {
                if (n.isText) return;
                if (n.tag == "tr") {
                    std::string line;
                    std::function<void(const HtmlNode&)> walkCells = [&](const HtmlNode& c) {
                        if (c.isText) return;
                        if (c.tag == "td" || c.tag == "th") {
                            std::string t = trimSpace(nodeText(c));
                            if (!line.empty()) line += " | ";
                            line += t;
                            return;
                        }
                        for (const auto& gc : c.children) walkCells(gc);
                    };
                    for (const auto& c : n.children) walkCells(c);
                    if (!line.empty()) out += line + "\n";
                    return;
                }
                for (const auto& c : n.children) walkRows(c);
            };
            walkRows(node);
            out += "\n";
            return;
        }

        for (const auto& child : node.children) walk(child);
    };

    walk(root);

    if (trimSpace(out).empty()) return "no table found";
    return trimSpace(out);
}

std::string fetchExtractMeta(const std::string& body) {
    HtmlNode root = parseHtml(body);
    std::vector<std::string> lines;

    std::function<void(const HtmlNode&)> walk = [&](const HtmlNode& node) {
        if (node.isText) return;

        if (node.tag == "title") {
            std::string t = trimSpace(nodeText(node));
            if (!t.empty()) lines.push_back("title: " + t);
            return;
        }
        if (node.tag == "meta") {
            std::string name = node.attr("name");
            if (name.empty()) name = node.attr("property");
            std::string content = node.attr("content");
            if (!name.empty() && !content.empty()) {
                lines.push_back(name + ": " + content);
            }
            return;
        }

        for (const auto& child : node.children) walk(child);
    };

    walk(root);

    if (lines.empty()) return "no meta found";
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) out += "\n";
        out += lines[i];
    }
    return out;
}

} // namespace commands
} // namespace aip