#include "commands/fetch_html_parser.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>

namespace aip {
namespace commands {

namespace {

std::string lowerAscii(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

bool isVoidElement(const std::string& tag) {
    static const char* kVo[] = {"area", "base", "br", "col", "embed", "hr", "img",
                                "input", "link", "meta", "param", "source", "track", "wbr"};
    for (const char* v : kVo) if (tag == v) return true;
    return false;
}

void parseAttrs(const std::string& s, std::vector<std::pair<std::string, std::string>>& attrs) {
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        if (i >= s.size()) break;

        size_t nameStart = i;
        while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i])) &&
               s[i] != '=' && s[i] != '/' && s[i] != '>') {
            ++i;
        }
        if (i == nameStart) { ++i; continue; }
        std::string name = lowerAscii(s.substr(nameStart, i - nameStart));

        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;

        std::string value;
        if (i < s.size() && s[i] == '=') {
            ++i;
            while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
            if (i < s.size() && (s[i] == '"' || s[i] == '\'')) {
                char quote = s[i];
                ++i;
                size_t valStart = i;
                while (i < s.size() && s[i] != quote) ++i;
                value = s.substr(valStart, i - valStart);
                if (i < s.size()) ++i;
            } else {
                size_t valStart = i;
                while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i])) &&
                       s[i] != '>' && s[i] != '/') {
                    ++i;
                }
                value = s.substr(valStart, i - valStart);
            }
        }

        if (!name.empty()) attrs.emplace_back(name, unescapeHtml(value));
    }
}

// 构建器节点：用 unique_ptr 保证地址稳定，避免 vector 扩容导致指针失效。
struct BuilderNode {
    HtmlNode node;
    std::vector<std::unique_ptr<BuilderNode>> children;
    BuilderNode* parent = nullptr;
};

// 将构建器树转换为值树
HtmlNode toValueTree(const BuilderNode& b) {
    HtmlNode out = b.node;
    out.children.clear();
    out.children.reserve(b.children.size());
    for (const auto& child : b.children) {
        out.children.push_back(toValueTree(*child));
    }
    return out;
}

} // namespace

std::string unescapeHtml(const std::string& s) {
    static const std::map<std::string, std::string> kEntities = {
        {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""},
        {"&#39;", "'"}, {"&apos;", "'"}, {"&nbsp;", " "}, {"&mdash;", "—"},
        {"&ndash;", "–"}, {"&hellip;", "…"}, {"&middot;", "·"},
    };

    std::string out;
    out.reserve(s.size());
    size_t i = 0;
    while (i < s.size()) {
        if (s[i] != '&') { out.push_back(s[i]); ++i; continue; }

        size_t semi = s.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 10) {
            out.push_back(s[i]);
            ++i;
            continue;
        }
        std::string entity = s.substr(i, semi - i + 1);
        auto it = kEntities.find(entity);
        if (it != kEntities.end()) {
            out += it->second;
            i = semi + 1;
            continue;
        }
        if (entity.size() > 3 && entity[1] == '#') {
            bool hex = (entity.size() > 4 && (entity[2] == 'x' || entity[2] == 'X'));
            std::string numStr = hex ? entity.substr(3, entity.size() - 4)
                                     : entity.substr(2, entity.size() - 3);
            unsigned long code = 0;
            try {
                code = std::stoul(numStr, nullptr, hex ? 16 : 10);
            } catch (...) {
                out.push_back(s[i]);
                ++i;
                continue;
            }
            if (code < 0x80) {
                out.push_back(static_cast<char>(code));
            } else if (code < 0x800) {
                out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            } else if (code < 0x10000) {
                out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            } else {
                out.push_back(static_cast<char>(0xF0 | (code >> 18)));
                out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            }
            i = semi + 1;
            continue;
        }
        out.push_back(s[i]);
        ++i;
    }
    return out;
}

HtmlNode parseHtml(const std::string& html) {
    BuilderNode root;
    root.node.tag = "#document";

    BuilderNode* current = &root;

    size_t i = 0;
    const size_t n = html.size();

    while (i < n) {
        if (html[i] != '<') {
            size_t start = i;
            while (i < n && html[i] != '<') ++i;
            std::string text = html.substr(start, i - start);
            if (!trimSpace(text).empty()) {
                auto child = std::make_unique<BuilderNode>();
                child->node.isText = true;
                child->node.text = unescapeHtml(text);
                child->node.parentTag = current->node.tag;
                child->parent = current;
                current->children.push_back(std::move(child));
            }
            continue;
        }

        if (html.compare(i, 4, "<!--") == 0) {
            size_t end = html.find("-->", i + 4);
            i = (end == std::string::npos) ? n : end + 3;
            continue;
        }

        if (html.compare(i, 2, "<!") == 0 || html.compare(i, 2, "<?") == 0) {
            size_t end = html.find('>', i);
            i = (end == std::string::npos) ? n : end + 1;
            continue;
        }

        if (html.compare(i, 2, "</") == 0) {
            size_t end = html.find('>', i);
            if (end == std::string::npos) { i = n; break; }
            std::string tag = lowerAscii(trimSpace(html.substr(i + 2, end - i - 2)));
            BuilderNode* walk = current;
            while (walk != nullptr && walk != &root) {
                if (walk->node.tag == tag) {
                    current = walk->parent ? walk->parent : &root;
                    break;
                }
                walk = walk->parent;
            }
            i = end + 1;
            continue;
        }

        size_t end = html.find('>', i);
        if (end == std::string::npos) { i = n; break; }

        std::string inner = html.substr(i + 1, end - i - 1);
        bool selfClose = false;
        if (!inner.empty() && inner.back() == '/') {
            selfClose = true;
            inner.pop_back();
        }

        size_t nameEnd = 0;
        while (nameEnd < inner.size() &&
               !std::isspace(static_cast<unsigned char>(inner[nameEnd])) &&
               inner[nameEnd] != '/') {
            ++nameEnd;
        }
        std::string tag = lowerAscii(inner.substr(0, nameEnd));
        if (tag.empty()) { i = end + 1; continue; }

        auto node = std::make_unique<BuilderNode>();
        node->node.tag = tag;
        node->node.parentTag = current->node.tag;
        parseAttrs(inner.substr(nameEnd), node->node.attrs);
        node->parent = current;

        BuilderNode* inserted = node.get();
        current->children.push_back(std::move(node));

        if (!selfClose && !isVoidElement(tag)) {
            current = inserted;
        }

        i = end + 1;
    }

    return toValueTree(root);
}

} // namespace commands
} // namespace aip