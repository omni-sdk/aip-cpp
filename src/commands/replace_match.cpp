#include "commands/replace_match.h"

#include <algorithm>
#include <sstream>
#include <vector>

namespace lep {
namespace commands {

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> lines;
    std::string cur;
    for (char c : s) {
        if (c == '\n') { lines.push_back(cur); cur.clear(); }
        else if (c != '\r') { cur.push_back(c); }
    }
    lines.push_back(cur);
    return lines;
}

std::string joinLines(const std::vector<std::string>& lines) {
    std::string out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) out += "\n";
        out += lines[i];
    }
    return out;
}

int countOccurrences(const std::string& content, const std::string& raw) {
    if (raw.empty()) return 0;
    int count = 0;
    size_t pos = 0;
    while ((pos = content.find(raw, pos)) != std::string::npos) {
        ++count;
        pos += raw.size();
    }
    return count;
}

std::string replaceAll(const std::string& content, const std::string& raw, const std::string& to) {
    if (raw.empty()) return content;
    std::string out;
    size_t pos = 0;
    while (true) {
        size_t found = content.find(raw, pos);
        if (found == std::string::npos) {
            out += content.substr(pos);
            break;
        }
        out += content.substr(pos, found - pos);
        out += to;
        pos = found + raw.size();
    }
    return out;
}

// 忽略每行首尾空白的模糊匹配
bool fuzzyMatch(const std::string& content, const std::string& raw) {
    std::vector<std::string> contentLines = splitLines(content);
    std::vector<std::string> rawLines = splitLines(raw);
    if (rawLines.empty()) return false;

    for (size_t i = 0; i < contentLines.size(); ++i) {
        if (trimSpace(contentLines[i]) != trimSpace(rawLines[0])) continue;
        if (i + rawLines.size() > contentLines.size()) return false;
        bool allMatch = true;
        for (size_t j = 0; j < rawLines.size(); ++j) {
            if (trimSpace(contentLines[i + j]) != trimSpace(rawLines[j])) {
                allMatch = false;
                break;
            }
        }
        if (allMatch) return true;
    }
    return false;
}

std::string leadingWhitespace(const std::string& s) {
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(0, i);
}

// 忽略每行首尾空白的模糊替换，替换所有匹配
std::string fuzzyReplace(const std::string& content, const std::string& raw, const std::string& to) {
    std::vector<std::string> contentLines = splitLines(content);
    std::vector<std::string> rawLines = splitLines(raw);
    std::vector<std::string> toLines = splitLines(to);
    std::vector<std::string> result;

    size_t i = 0;
    while (i < contentLines.size()) {
        if (i + rawLines.size() <= contentLines.size()) {
            bool allMatch = true;
            for (size_t j = 0; j < rawLines.size(); ++j) {
                if (trimSpace(contentLines[i + j]) != trimSpace(rawLines[j])) {
                    allMatch = false;
                    break;
                }
            }
            if (allMatch) {
                std::string leading = leadingWhitespace(contentLines[i]);
                for (const auto& tl : toLines) {
                    result.push_back(tl.empty() ? "" : leading + tl);
                }
                i += rawLines.size();
                continue;
            }
        }
        result.push_back(contentLines[i]);
        ++i;
    }
    return joinLines(result);
}

int similarityScore(const std::string& a, const std::string& b) {
    if (a == b) return 100;
    if (a.empty() || b.empty()) return 0;
    size_t maxLen = std::max(a.size(), b.size());
    int common = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
        if (a[i] == b[i]) ++common;
        else break;
    }
    return static_cast<int>(common * 100 / maxLen);
}

std::string buildDiagnostic(const std::string& content, const std::string& raw) {
    std::ostringstream diag;
    diag << "no match found";

    bool hasCRLF = content.find("\r\n") != std::string::npos;
    bool rawHasCRLF = raw.find("\r\n") != std::string::npos;
    if (hasCRLF && !rawHasCRLF) diag << "; file uses CRLF, raw uses LF";
    else if (!hasCRLF && rawHasCRLF) diag << "; file uses LF, raw uses CRLF";

    std::vector<std::string> rawLines = splitLines(raw);
    std::string rawFirstLine = rawLines.empty() ? "" : trimSpace(rawLines[0]);
    std::string bestLine;
    int bestScore = 0;
    for (const auto& line : splitLines(content)) {
        std::string lineTrim = trimSpace(line);
        if (lineTrim == rawFirstLine) {
            bestLine = line;
            bestScore = 100;
            break;
        }
        int score = similarityScore(lineTrim, rawFirstLine);
        if (score > bestScore) {
            bestScore = score;
            bestLine = line;
        }
    }
    if (!bestLine.empty()) {
        diag << "; closest line: \"" << bestLine << "\" (similarity " << bestScore << "%)";
    }

    if (rawLines.size() > 1 && rawLines.size() > splitLines(content).size()) {
        diag << "; raw has " << rawLines.size() << " lines but file only has "
             << splitLines(content).size() << " lines";
    }

    return diag.str();
}

} // namespace

MatchResult smartMatch(const std::string& content, const std::string& raw, const std::string& to) {
    MatchResult res;

    // 第一优先：精确匹配
    if (content.find(raw) != std::string::npos) {
        res.matched = true;
        res.count = countOccurrences(content, raw);
        if (res.count > 1) res.diagnostic = "replaced " + std::to_string(res.count) + " occurrences";
        res.replacedStr = replaceAll(content, raw, to);
        return res;
    }

    // 第二优先：CRLF/LF 归一化匹配
    {
        std::string normalizedContent = content;
        std::string normalizedRaw = raw;
        {
            std::string tmp;
            for (size_t i = 0; i < normalizedContent.size(); ++i) {
                if (normalizedContent[i] == '\r' && i + 1 < normalizedContent.size() &&
                    normalizedContent[i + 1] == '\n') {
                    tmp += '\n';
                    ++i;
                } else {
                    tmp += normalizedContent[i];
                }
            }
            normalizedContent.swap(tmp);
        }
        {
            std::string tmp;
            for (size_t i = 0; i < normalizedRaw.size(); ++i) {
                if (normalizedRaw[i] == '\r' && i + 1 < normalizedRaw.size() &&
                    normalizedRaw[i + 1] == '\n') {
                    tmp += '\n';
                    ++i;
                } else {
                    tmp += normalizedRaw[i];
                }
            }
            normalizedRaw.swap(tmp);
        }
        if (normalizedContent.find(normalizedRaw) != std::string::npos) {
            res.matched = true;
            res.count = countOccurrences(normalizedContent, normalizedRaw);
            std::string replaced = replaceAll(normalizedContent, normalizedRaw, to);
            // 保留原始换行符
            if (content.find("\r\n") != std::string::npos && to.find("\r\n") == std::string::npos) {
                std::string tmp;
                for (size_t i = 0; i < replaced.size(); ++i) {
                    if (replaced[i] == '\n') {
                        tmp += "\r\n";
                    } else {
                        tmp += replaced[i];
                    }
                }
                replaced.swap(tmp);
            }
            res.replacedStr = replaced;
            res.diagnostic = "matched after CRLF normalization";
            if (content.find("\r\n") != std::string::npos && raw.find("\r\n") == std::string::npos) {
                res.diagnostic = "file uses CRLF, matched after normalization";
            }
            if (res.count > 1) {
                res.diagnostic += ", replaced " + std::to_string(res.count) + " occurrences";
            }
            return res;
        }
    }

    // 第三优先：忽略行首尾空白匹配
    if (fuzzyMatch(content, raw)) {
        res.matched = true;
        res.count = 1;
        res.replacedStr = fuzzyReplace(content, raw, to);
        res.diagnostic = "matched after whitespace normalization";
        return res;
    }

    res.diagnostic = buildDiagnostic(content, raw);
    return res;
}

} // namespace commands
} // namespace lep