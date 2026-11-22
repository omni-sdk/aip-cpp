#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

namespace {

// 通配符转正则：* -> .*，? -> .，其余转义
std::string wildcardToRegex(const std::string& pattern) {
    std::string out;
    out.reserve(pattern.size() * 2);
    for (char c : pattern) {
        switch (c) {
            case '*': out += ".*"; break;
            case '?': out += "."; break;
            case '.': out += "\\."; break;
            case '+': out += "\\+"; break;
            case '(': out += "\\("; break;
            case ')': out += "\\)"; break;
            case '[': out += "\\["; break;
            case ']': out += "\\]"; break;
            case '{': out += "\\{"; break;
            case '}': out += "\\}"; break;
            case '^': out += "\\^"; break;
            case '$': out += "\\$"; break;
            case '|': out += "\\|"; break;
            case '\\': out += "\\\\"; break;
            default: out.push_back(c); break;
        }
    }
    return out;
}

bool looksLikeWildcard(const std::string& s) {
    return s.find('*') != std::string::npos || s.find('?') != std::string::npos;
}

} // namespace

class FindCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string searchPath = params.mainParam;
        if (searchPath.empty()) searchPath = "./";
        std::string rootDir = engine::resolvePath(searchPath);

        std::error_code ec;
        if (!fs::exists(rootDir, ec) || !fs::is_directory(rootDir, ec)) {
            return engine::Result::error(
                "", "find: path not found or not a directory: " + searchPath);
        }

        std::string namePattern = params.getString("name");
        std::string textPattern = params.getString("text");

        if (namePattern.empty() && textPattern.empty()) {
            return engine::Result::error("", "find: missing name or text parameter");
        }

        std::regex nameRegex;
        std::regex textRegex;
        try {
            if (!namePattern.empty()) {
                std::string effective = looksLikeWildcard(namePattern)
                                            ? wildcardToRegex(namePattern)
                                            : namePattern;
                nameRegex = std::regex(effective, std::regex::ECMAScript | std::regex::icase);
            }
            if (!textPattern.empty()) {
                textRegex = std::regex(textPattern, std::regex::ECMAScript);
            }
        } catch (const std::exception&) {
            return engine::Result::error("", "find: invalid name pattern");
        }

        std::vector<std::string> results;

        for (auto it = fs::recursive_directory_iterator(rootDir, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            const auto& entry = *it;
            std::error_code fec;
            if (!entry.is_regular_file(fec)) continue;

            std::string fname = entry.path().filename().string();

            if (!namePattern.empty()) {
                if (!std::regex_match(fname, nameRegex)) continue;
            }

            if (!textPattern.empty()) {
                std::ifstream f(entry.path(), std::ios::binary);
                if (!f) continue;
                std::ostringstream oss;
                oss << f.rdbuf();
                f.close();
                if (!std::regex_search(oss.str(), textRegex)) continue;
            }

            results.push_back(engine::toRelativePath(entry.path().string()));
        }

        std::sort(results.begin(), results.end());

        if (results.empty()) return engine::Result::success("", std::string(""));

        std::ostringstream out;
        for (size_t i = 0; i < results.size(); ++i) {
            if (i > 0) out << "\n";
            out << results[i];
        }
        return engine::Result::success("", out.str());
    }

    std::string getMeta() const override {
        return R"(## 递归查找文件
find

### 参数说明
id:参考id规则
sentry:参考sentry规则
path:搜索根路径，可选，默认 ./
name:可选，文件名匹配；支持通配/正则，单行或多行sentry模式
text:可选，文件内容匹配；关键词/正则，单行或多行sentry模式

### 示例
- # 递归查找包含 hello 文本内容的所有文件
find#kers7t:
text:hello

- # 递归查找 txt 后缀文件
find#kers7t:
name:*.txt

- # 组合查找
find#t5s2d:./tmp
name:.*\.txt$
text:关键词)";
    }
};

static struct FindRegistrar {
    FindRegistrar() { engine::getDefaultRegister().registerCommand("find", std::make_shared<FindCommand>()); }
} _find_reg;

} // namespace commands
} // namespace aip