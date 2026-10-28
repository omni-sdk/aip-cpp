#include "engine/extract.h"

#include <regex>

#include "engine/common.h"
#include "engine/inspect.h"
#include "engine/register.h"

namespace aip {
namespace engine {

namespace {

// commandStartPattern 匹配 AIP 指令头，允许出现在文本行任意位置。
// 指令名可含命名空间（点分隔）、连字符、下划线，但不能以数字开头。
// id 长度 2~32，由字母、数字、连字符、下划线组成。
const std::regex& commandStartPattern() {
    static const std::regex pattern(
        R"(([a-zA-Z][a-zA-Z0-9_-]*(\.[a-zA-Z][a-zA-Z0-9_-]*)*#[a-zA-Z0-9_-]{2,32}(:[^\n]*|@[a-zA-Z0-9_-]{2,32}:)))");
    return pattern;
}

bool isTokenChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '_';
}

// 检查匹配起点是否合法：起点为行首，或前一个字符不是 token 字符。
bool isCommandStartValid(const std::string& line, size_t start) {
    if (start == 0) return true;
    return !isTokenChar(line[start - 1]);
}

std::string trimRightSpace(const std::string& s) {
    size_t l = s.find_last_not_of(" \t\r\n");
    if (l == std::string::npos) return "";
    return s.substr(0, l + 1);
}

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

std::string trimLeftSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t");
    if (f == std::string::npos) return "";
    return s.substr(f);
}

// 判断一行是否是指定 sentry 的哨兵结束行。
// 规则：trim 后等于 sentry → 是；trim 后以 sentry 开头且 sentry 后第一个字符不是 token 字符 → 是。
bool isSentinelEnd(const std::string& line, const std::string& sentry) {
    std::string trimmed = trimSpace(line);
    if (trimmed == sentry) return true;
    if (trimmed.size() > sentry.size() && trimmed.compare(0, sentry.size(), sentry) == 0) {
        char rest = trimmed[sentry.size()];
        if (!isTokenChar(rest)) return true;
    }
    return false;
}

void extractRecursive(const std::string& input, std::vector<std::string>& commands,
                      std::vector<std::string>& restParts);

} // namespace

std::pair<std::vector<std::string>, std::string> ExtractCommands(const std::string& input) {
    std::vector<std::string> commands;
    std::vector<std::string> restParts;
    extractRecursive(input, commands, restParts);
    std::string rest;
    for (size_t i = 0; i < restParts.size(); ++i) {
        if (i > 0) rest += "\n";
        rest += restParts[i];
    }
    return {commands, rest};
}

namespace {

void extractRecursive(const std::string& input, std::vector<std::string>& commands,
                      std::vector<std::string>& restParts) {
    std::vector<std::string> lines;
    {
        std::string cur;
        for (char c : input) {
            if (c == '\n') { lines.push_back(cur); cur.clear(); }
            else cur.push_back(c);
        }
        lines.push_back(cur);
    }

    const std::regex& pattern = commandStartPattern();

    size_t i = 0;
    while (i < lines.size()) {
        const std::string& line = lines[i];
        if (trimSpace(line).empty()) { restParts.push_back(line); ++i; continue; }

        std::vector<std::pair<size_t, size_t>> matches;
        for (std::sregex_iterator it(line.begin(), line.end(), pattern), end; it != end; ++it) {
            matches.emplace_back(static_cast<size_t>(it->position()), static_cast<size_t>(it->position() + it->length()));
        }
        if (matches.empty()) { restParts.push_back(line); ++i; continue; }

        bool extracted = false;
        for (const auto& m : matches) {
            size_t start = m.first;
            size_t end = m.second;
            if (!isCommandStartValid(line, start)) continue;
            std::string headerPart = line.substr(start, end - start);
            std::string cmdRaw, id, mainPath, mainSentry;
            if (!parseHeader(headerPart, cmdRaw, id, mainPath, mainSentry)) continue;
            if (!isValidID(id)) continue;

            if (!mainSentry.empty()) {
                if (!isValidSentry(mainSentry)) continue;
                std::string cmd = line.substr(start);
                bool found = false;
                std::string endSuffix;
                size_t j = i + 1;
                while (j < lines.size()) {
                    if (isSentinelEnd(lines[j], mainSentry)) {
                        cmd += "\n" + mainSentry;
                        found = true;
                        std::string suffix = trimRightSpace(trimSpace(lines[j]));
                        if (suffix.size() > mainSentry.size()) {
                            endSuffix = suffix.substr(mainSentry.size());
                        }
                        break;
                    }
                    cmd += "\n" + lines[j];
                    ++j;
                }
                if (!found) continue;
                commands.push_back(cmd);
                if (start > 0) restParts.push_back(line.substr(0, start));
                if (!endSuffix.empty()) {
                    // 对后缀文本递归提取，支持哨兵结束行后跟另一指令
                    extractRecursive(trimLeftSpace(endSuffix), commands, restParts);
                }
                i = j + 1;
                extracted = true;
                break;
            }

            commands.push_back(line.substr(start));
            if (start > 0) restParts.push_back(line.substr(0, start));
            ++i;
            extracted = true;
            break;
        }

        if (!extracted) { restParts.push_back(line); ++i; }
    }
}

} // namespace

} // namespace engine
} // namespace aip