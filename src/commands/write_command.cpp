#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/encoding.h"
#include "engine/workspace.h"
#include "engine/result.h"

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

// 按 rune 切分 UTF-8 字符串
std::vector<std::string> splitRunes(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = 1;
        if (c < 0x80) len = 1;
        else if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        if (i + len > s.size()) len = s.size() - i;
        out.push_back(s.substr(i, len));
        i += len;
    }
    return out;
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

} // namespace

class WriteCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "write: missing path");

        std::string path = engine::resolvePath(relPath);
        {
            std::error_code ec;
            if (!fs::exists(path, ec)) {
                engine::Result r = engine::Result::error("", "write: file not found: " + relPath, "42");
                return r;
            }
        }

        std::string content = params.getString("text");
        std::string spanStr = params.getString("span");
        std::string rangeStr = params.getString("range");
        std::string encodingStr = engine::normalizeEncoding(params.getString("encoding"));
        if (encodingStr.empty()) encodingStr = "utf-8";

        if (!engine::isEncodingSupported(encodingStr)) {
            return engine::Result::error("", "write encoding failed: unsupported encoding: " + encodingStr);
        }

        // 优先处理 range（字符区间覆盖）
        if (!rangeStr.empty()) return writeByRange(path, content, rangeStr, encodingStr);
        if (spanStr.empty()) return writeAll(path, content, encodingStr);
        return writeBySpan(path, content, spanStr, encodingStr);
    }

    std::string getMeta() const override {
        return R"(## 覆盖性修改文件
write

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:目标文件路径
span:可选，行范围 start,end；不填为全文件覆盖修改
range:可选，字符偏移范围 start,end
encoding:可选，文件编码[utf8|utf16|utf16le|utf16be|gbk|gb2312|gb18030|big5]，默认utf8

### 示例
- # 全文件覆盖
write#c8gh7p:./hello.txt
text@X5k2p5:
hello this is new content
X5k2p5

- # 局部修改 2-3 行
write#c8gh7p:./hello.txt
span:2,3
text@X5k2p5:
hello this is new content
X5k2p5)";
    }

private:
    engine::Result writeAll(const std::string& path, const std::string& content,
                            const std::string& encoding) {
        std::string encoded;
        std::string errMsg;
        if (!engine::encodeFromUtf8(content, encoding, encoded, errMsg)) {
            return engine::Result::error("", "write encoding failed: " + errMsg);
        }
        if (!writeAllBytes(path, encoded, errMsg)) {
            return engine::Result::error("", "write file failed: " + errMsg);
        }
        return engine::Result::success("", engine::toRelativePath(path));
    }

    engine::Result writeByRange(const std::string& path, const std::string& content,
                                const std::string& rangeStr, const std::string& encoding) {
        std::string raw;
        if (!readAll(path, raw)) return engine::Result::error("", "write read file failed");

        std::string fileContent;
        std::string errMsg;
        if (!engine::decodeToUtf8(raw, encoding, fileContent, errMsg)) {
            return engine::Result::error("", "write decode failed: " + errMsg);
        }

        auto comma = rangeStr.find(',');
        std::string startStr = comma == std::string::npos ? rangeStr : rangeStr.substr(0, comma);
        int startChar = 0;
        try { startChar = std::stoi(trimSpace(startStr)); } catch (...) {
            return engine::Result::error("", "write: invalid start char in range");
        }
        if (startChar < 1) return engine::Result::error("", "write: invalid start char in range");

        std::vector<std::string> runes = splitRunes(fileContent);
        int totalChars = static_cast<int>(runes.size());

        if (startChar > totalChars) {
            return engine::Result::error("", "write: start char " + std::to_string(startChar) +
                                                " exceeds total chars " + std::to_string(totalChars));
        }

        int endChar = 0;
        if (comma != std::string::npos) {
            std::string endStr = trimSpace(rangeStr.substr(comma + 1));
            if (!endStr.empty()) {
                try { endChar = std::stoi(endStr); } catch (...) {
                    return engine::Result::error("", "write: invalid end char in range");
                }
                if (endChar < startChar) {
                    return engine::Result::error("", "write: invalid end char in range");
                }
            }
        }
        if (endChar == 0 || endChar > totalChars) endChar = totalChars;

        std::string prefix;
        for (int i = 0; i < startChar - 1; ++i) prefix += runes[i];
        std::string suffix;
        for (int i = endChar; i < totalChars; ++i) suffix += runes[i];

        std::string newContent = prefix + content + suffix;

        std::string encoded;
        if (!engine::encodeFromUtf8(newContent, encoding, encoded, errMsg)) {
            return engine::Result::error("", "write encoding failed: " + errMsg);
        }
        if (!writeAllBytes(path, encoded, errMsg)) {
            return engine::Result::error("", "write file failed: " + errMsg);
        }
        return engine::Result::success("", engine::toRelativePath(path));
    }

    engine::Result writeBySpan(const std::string& path, const std::string& content,
                               const std::string& spanStr, const std::string& encoding) {
        std::string raw;
        if (!readAll(path, raw)) return engine::Result::error("", "write read file failed");

        std::string fileContent;
        std::string errMsg;
        if (!engine::decodeToUtf8(raw, encoding, fileContent, errMsg)) {
            return engine::Result::error("", "write decode failed: " + errMsg);
        }

        auto comma = spanStr.find(',');
        std::string startStr = comma == std::string::npos ? spanStr : spanStr.substr(0, comma);
        int startLine = 0;
        try { startLine = std::stoi(trimSpace(startStr)); } catch (...) {
            return engine::Result::error("", "write: invalid start line in span");
        }
        if (startLine < 1) return engine::Result::error("", "write: invalid start line in span");

        int endLine = 0;
        if (comma != std::string::npos) {
            std::string endStr = trimSpace(spanStr.substr(comma + 1));
            if (!endStr.empty()) {
                try { endLine = std::stoi(endStr); } catch (...) {
                    return engine::Result::error("", "write: invalid end line in span");
                }
                if (endLine < startLine) {
                    return engine::Result::error("", "write: invalid end line in span");
                }
            }
        }

        std::vector<std::string> lines = splitLinesKeepEmpty(fileContent);
        int totalLines = static_cast<int>(lines.size());

        if (startLine > totalLines) {
            return engine::Result::error("", "write: start line " + std::to_string(startLine) +
                                                " exceeds total lines " + std::to_string(totalLines));
        }
        if (endLine == 0 || endLine > totalLines) endLine = totalLines;

        std::vector<std::string> newLines;
        for (int i = 0; i < startLine - 1; ++i) newLines.push_back(lines[i]);
        {
            std::vector<std::string> contentLines = splitLinesKeepEmpty(content);
            // 去掉末尾因 content 以 \n 结尾产生的空行，与 Go 版 strings.Split 行为一致
            if (!contentLines.empty() && contentLines.back().empty() &&
                !content.empty() && content.back() == '\n') {
                contentLines.pop_back();
            }
            for (auto& cl : contentLines) newLines.push_back(cl);
        }
        for (int i = endLine; i < totalLines; ++i) newLines.push_back(lines[i]);

        std::string newContent;
        for (size_t i = 0; i < newLines.size(); ++i) {
            if (i > 0) newContent += "\n";
            newContent += newLines[i];
        }

        std::string encoded;
        if (!engine::encodeFromUtf8(newContent, encoding, encoded, errMsg)) {
            return engine::Result::error("", "write encoding failed: " + errMsg);
        }
        if (!writeAllBytes(path, encoded, errMsg)) {
            return engine::Result::error("", "write file failed: " + errMsg);
        }
        return engine::Result::success("", engine::toRelativePath(path));
    }

    static bool writeAllBytes(const std::string& path, const std::string& bytes, std::string& errMsg) {
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (!f) { errMsg = "cannot open file for writing"; return false; }
        f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!f) { errMsg = "write file failed"; return false; }
        f.close();
        return true;
    }
};

static struct WriteRegistrar {
    WriteRegistrar() { engine::getDefaultRegister().registerCommand("write", std::make_shared<WriteCommand>()); }
} _write_reg;

} // namespace commands
} // namespace aip