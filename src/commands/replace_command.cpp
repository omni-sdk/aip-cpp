#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/encoding.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include "commands/replace_match.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

bool readAll(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream oss;
    oss << f.rdbuf();
    out = oss.str();
    return true;
}

bool writeAll(const std::string& path, const std::string& bytes, std::string& errMsg) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) { errMsg = "cannot open file for writing"; return false; }
    f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!f) { errMsg = "write file failed"; return false; }
    f.close();
    return true;
}

std::vector<std::string> splitLinesKeepEmpty(const std::string& s) {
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

} // namespace

class ReplaceCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "replace: missing path");
        std::string path = engine::resolvePath(relPath);

        std::string raw = params.getString("raw");
        std::string to = params.getString("new");
        if (to.empty()) to = params.getString("to");
        if (to.empty()) to = params.getString("to");

        std::string span = params.getString("span");
        if (span.empty()) span = params.getString("lines");

        std::string encodingStr = engine::normalizeEncoding(params.getString("encoding"));
        if (encodingStr.empty()) encodingStr = "utf-8";

        if (!engine::isEncodingSupported(encodingStr)) {
            return engine::Result::error("", "replace: unsupported encoding: " + encodingStr);
        }

        if (!span.empty()) return replaceBySpan(path, span, raw, to, encodingStr);

        if (raw.empty()) {
            return engine::Result::error("", "replace: missing raw content or span parameter");
        }

        std::error_code ec;
        if (!fs::exists(path, ec)) {
            return engine::Result::error("", "replace stat failed: file not found: " + relPath);
        }

        if (fs::is_directory(path, ec)) return replaceInDir(path, raw, to, encodingStr);

        return replaceInFile(path, raw, to, encodingStr);
    }

    std::string getMeta() const override {
        return R"(## 替换内容
replace

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:目标文件/目录路径；目录则递归替换
raw:需要被替换的原始内容，多行sentry模式
new:替换后的新内容，多行sentry模式
span:可选，行范围 start,end，限定仅在此区间替换
encoding:可选，文件编码[utf8|utf16|utf16le|utf16be|gbk|gb2312|gb18030|big5]，默认utf8

### 示例
- # 替换 hello 为 hi
replace#ktrs2p:./hello.txt
raw@kyuo2p:
hello
kyuo2p
new@kyuo5p:
hi
kyuo5p

- # 递归替换
replace#ktrs2p:./
raw@kyuo2p:
hello
kyuo2p
new@kyuo5p:
hi
kyuo5p)";
    }

private:
    engine::Result replaceInFile(const std::string& path, const std::string& raw,
                                 const std::string& to, const std::string& encoding) {
        std::string rawBytes;
        if (!readAll(path, rawBytes)) return engine::Result::error("", "replace failed: cannot read file");

        std::string content;
        std::string errMsg;
        if (!engine::decodeToUtf8(rawBytes, encoding, content, errMsg)) {
            return engine::Result::error("", "replace failed: " + errMsg);
        }

        // 空 raw：替换空行（与 Go 版行为对齐）
        if (raw.empty()) {
            if (content.find("\n\n") != std::string::npos) {
                std::string newStr;
                std::string replaceTo = "\n" + to + "\n";
                size_t pos = 0;
                while (true) {
                    size_t found = content.find("\n\n", pos);
                    if (found == std::string::npos) {
                        newStr += content.substr(pos);
                        break;
                    }
                    newStr += content.substr(pos, found - pos);
                    newStr += replaceTo;
                    pos = found + 2;
                }
                std::string encoded;
                if (!engine::encodeFromUtf8(newStr, encoding, encoded, errMsg)) {
                    return engine::Result::error("", "replace failed: " + errMsg);
                }
                if (!writeAll(path, encoded, errMsg)) {
                    return engine::Result::error("", "replace failed: " + errMsg);
                }
                return engine::Result::success("", "replaced blank lines");
            }
            engine::Result r = engine::Result::error("", "no blank lines found", "40");
            r.data = std::string("no blank lines found");
            return r;
        }

        MatchResult match = smartMatch(content, raw, to);
        if (!match.matched) {
            engine::Result r = engine::Result::error("", match.diagnostic, "40");
            r.data = match.diagnostic;
            return r;
        }

        std::string encoded;
        if (!engine::encodeFromUtf8(match.replacedStr, encoding, encoded, errMsg)) {
            return engine::Result::error("", "replace failed: " + errMsg);
        }
        if (!writeAll(path, encoded, errMsg)) {
            return engine::Result::error("", "replace failed: " + errMsg);
        }
        return engine::Result::success("", engine::toRelativePath(path));
    }

    engine::Result replaceInDir(const std::string& dir, const std::string& raw,
                                const std::string& to, const std::string& encoding) {
        int count = 0;
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(dir, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            const auto& entry = *it;
            std::error_code fec;
            if (!entry.is_regular_file(fec)) continue;
            std::string rawBytes;
            if (!readAll(entry.path().string(), rawBytes)) continue;
            std::string content;
            std::string errMsg;
            if (!engine::decodeToUtf8(rawBytes, encoding, content, errMsg)) continue;
            MatchResult match = smartMatch(content, raw, to);
            if (!match.matched) continue;
            std::string encoded;
            if (!engine::encodeFromUtf8(match.replacedStr, encoding, encoded, errMsg)) continue;
            if (!writeAll(entry.path().string(), encoded, errMsg)) continue;
            ++count;
        }
        return engine::Result::success("", "replaced " + std::to_string(count) + " files");
    }

    engine::Result replaceBySpan(const std::string& path, const std::string& span,
                                 const std::string& raw, const std::string& to,
                                 const std::string& encoding) {
        auto comma = span.find(',');
        std::string startStr = comma == std::string::npos ? span : span.substr(0, comma);
        int startLine = 0;
        try { startLine = std::stoi(trimSpace(startStr)); } catch (...) {
            return engine::Result::error("", "replace: invalid start line in span parameter");
        }
        if (startLine < 1) {
            return engine::Result::error("", "replace: invalid start line in span parameter");
        }

        int endLine = 0;
        if (comma != std::string::npos) {
            std::string endStr = trimSpace(span.substr(comma + 1));
            if (!endStr.empty()) {
                try { endLine = std::stoi(endStr); } catch (...) {
                    return engine::Result::error("", "replace: invalid end line in span parameter");
                }
            }
        }

        std::string rawBytes;
        std::string errMsg;
        bool exists = readAll(path, rawBytes);

        if (!exists) {
            if (!to.empty()) {
                std::string encoded;
                if (!engine::encodeFromUtf8(to, encoding, encoded, errMsg)) {
                    return engine::Result::error("", "replace: encode failed: " + errMsg);
                }
                std::error_code ec;
                fs::create_directories(fs::path(path).parent_path(), ec);
                if (!writeAll(path, encoded, errMsg)) {
                    return engine::Result::error("", "replace failed: " + errMsg);
                }
                return engine::Result::success("", engine::toRelativePath(path));
            }
            return engine::Result::error("", "replace: read file failed: file not found");
        }

        std::string content;
        if (!engine::decodeToUtf8(rawBytes, encoding, content, errMsg)) {
            return engine::Result::error("", "replace: decode failed: " + errMsg);
        }

        std::vector<std::string> fileLines = splitLinesKeepEmpty(content);
        if (!fileLines.empty() && fileLines.back().empty()) fileLines.pop_back();
        int totalLines = static_cast<int>(fileLines.size());

        if (totalLines == 0) {
            std::string encoded;
            if (!engine::encodeFromUtf8(to, encoding, encoded, errMsg)) {
                return engine::Result::error("", "replace: encode failed: " + errMsg);
            }
            if (!writeAll(path, encoded, errMsg)) {
                return engine::Result::error("", "replace failed: " + errMsg);
            }
            return engine::Result::success("", engine::toRelativePath(path));
        }

        if (startLine > totalLines + 1) {
            return engine::Result::error(
                "", "replace: start line " + std::to_string(startLine) +
                        " exceeds total lines + 1 (" + std::to_string(totalLines + 1) + ")");
        }
        if (endLine == 0 || endLine > totalLines) endLine = totalLines;

        std::vector<std::string> rangeLines;
        for (int i = startLine - 1; i < endLine; ++i) rangeLines.push_back(fileLines[i]);
        std::string rangeContent = joinLines(rangeLines);

        std::vector<std::string> newLines;
        if (raw.empty()) {
            // 空 raw 在 span 模式下替换整个行范围
            for (int i = 0; i < startLine - 1; ++i) newLines.push_back(fileLines[i]);
            for (auto& l : splitLinesKeepEmpty(to)) newLines.push_back(l);
            for (int i = endLine; i < totalLines; ++i) newLines.push_back(fileLines[i]);
        } else {
            MatchResult match = smartMatch(rangeContent, raw, to);
            if (!match.matched) {
                engine::Result r = engine::Result::error("", match.diagnostic, "40");
                r.data = match.diagnostic;
                return r;
            }
            for (int i = 0; i < startLine - 1; ++i) newLines.push_back(fileLines[i]);
            for (auto& l : splitLinesKeepEmpty(match.replacedStr)) newLines.push_back(l);
            for (int i = endLine; i < totalLines; ++i) newLines.push_back(fileLines[i]);
        }

        std::string newContent = joinLines(newLines);
        std::string encoded;
        if (!engine::encodeFromUtf8(newContent, encoding, encoded, errMsg)) {
            return engine::Result::error("", "replace: encode failed: " + errMsg);
        }
        if (!writeAll(path, encoded, errMsg)) {
            return engine::Result::error("", "replace failed: " + errMsg);
        }
        return engine::Result::success("", engine::toRelativePath(path));
    }
};

static struct ReplaceRegistrar {
    ReplaceRegistrar() { engine::getDefaultRegister().registerCommand("replace", std::make_shared<ReplaceCommand>()); }
} _replace_reg;

} // namespace commands
} // namespace aip