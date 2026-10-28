#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/encoding.h"
#include "engine/workspace.h"
#include "engine/result.h"

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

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

// 按行切分，保留空行，去掉 \r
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

} // namespace

class ReadCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "read: missing path");

        std::string encodingStr = engine::normalizeEncoding(params.getString("encoding"));
        if (encodingStr.empty()) encodingStr = "utf-8";

        if (!engine::isEncodingSupported(encodingStr)) {
            return engine::Result::error("", "read encoding error: unsupported encoding: " + encodingStr);
        }

        std::string spanStr = params.getString("span");
        std::string rangeStr = params.getString("range");

        if (!spanStr.empty() && !rangeStr.empty())
            return engine::Result::error("", "read: span and range are mutually exclusive, use only one");

        if (relPath.find('\n') != std::string::npos)
            return readMultiple(relPath, encodingStr);

        return readSingle(relPath, spanStr, rangeStr, encodingStr);
    }

    std::string getMeta() const override {
        return R"(## 读取文件
read

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:目标文件路径（可多行批量）
span:可选，行读取范围 start,end；end 留空代表读到末尾
range:可选，字符偏移读取范围 start,end；end 留空代表读到末尾
encoding:可选，文件编码[utf8|utf16|utf16le|utf16be|gbk|gb2312|gb18030|big5]，默认utf8

注意：span 与 range 互斥，只能用一个。

### 示例
- # 读取全部内容
read#c2gh2p:./hello.txt

- # 批量读取
read#c8gh7s@998s5a:
./a.txt
./b.txt
998s5a

- # 读取 1-3 行
read#c2gh2p:./hello.txt
span:1,3

- # 读取 20-30 字符
read#c2gh2p:./test.txt
range:20,30)";
    }

private:
    engine::Result readSingle(const std::string& relPath, const std::string& spanStr,
                              const std::string& rangeStr, const std::string& encoding) {
        std::string path = engine::resolvePath(relPath);
        std::string raw;
        if (!readAll(path, raw)) {
            engine::Result r = engine::Result::error("", "read: file not found: " + relPath, "42");
            return r;
        }

        std::string content;
        std::string errMsg;
        if (!engine::decodeToUtf8(raw, encoding, content, errMsg)) {
            return engine::Result::error("", "read encoding error: " + errMsg);
        }

        if (!rangeStr.empty()) return readByCharRange(content, rangeStr);
        if (!spanStr.empty()) return readByLineSpan(content, spanStr);
        return engine::Result::success("", content);
    }

    engine::Result readMultiple(const std::string& paths, const std::string& encoding) {
        std::istringstream iss(paths);
        std::string line;
        std::ostringstream result;
        bool first = true;

        while (std::getline(iss, line)) {
            line = trimSpace(line);
            if (line.empty()) continue;

            if (!first) result << "\n";
            first = false;
            result << "--- " << line << " ---\n";

            std::string path = engine::resolvePath(line);
            std::string raw;
            if (!readAll(path, raw)) {
                result << "read: file not found";
                continue;
            }
            std::string content;
            std::string errMsg;
            if (!engine::decodeToUtf8(raw, encoding, content, errMsg)) {
                result << "read encoding error: " << errMsg;
                continue;
            }
            result << content;
        }

        if (first) return engine::Result::success("", "no files read");
        return engine::Result::success("", result.str());
    }

    engine::Result readByLineSpan(const std::string& content, const std::string& span) {
        auto comma = span.find(',');
        std::string startStr = comma == std::string::npos ? span : span.substr(0, comma);
        int startLine = 0;
        try { startLine = std::stoi(trimSpace(startStr)); } catch (...) {
            return engine::Result::error("", "read: invalid start line in span");
        }
        if (startLine < 1) return engine::Result::error("", "read: invalid start line in span");

        int endLine = 0;
        if (comma != std::string::npos) {
            std::string endStr = trimSpace(span.substr(comma + 1));
            if (!endStr.empty()) {
                try { endLine = std::stoi(endStr); } catch (...) {
                    return engine::Result::error("", "read: invalid end line in span");
                }
                if (endLine < startLine)
                    return engine::Result::error("", "read: invalid end line in span");
            }
        }

        std::vector<std::string> lines = splitLines(content);
        int total = static_cast<int>(lines.size());
        if (startLine > total) {
            return engine::Result::error("", "read: start line " + std::to_string(startLine) +
                                                " exceeds total lines " + std::to_string(total));
        }
        if (endLine == 0 || endLine > total) endLine = total;

        std::ostringstream result;
        for (int i = startLine - 1; i < endLine; ++i) {
            if (i > startLine - 1) result << "\n";
            result << lines[i];
        }
        return engine::Result::success("", result.str());
    }

    engine::Result readByCharRange(const std::string& content, const std::string& range) {
        auto comma = range.find(',');
        std::string startStr = comma == std::string::npos ? range : range.substr(0, comma);
        int startChar = 0;
        try { startChar = std::stoi(trimSpace(startStr)); } catch (...) {
            return engine::Result::error("", "read: invalid start character in range");
        }
        if (startChar < 1) return engine::Result::error("", "read: invalid start character in range");

        std::vector<std::string> runes = splitRunes(content);
        int totalChars = static_cast<int>(runes.size());

        if (startChar > totalChars) {
            return engine::Result::error("", "read: start char " + std::to_string(startChar) +
                                                " exceeds total chars " + std::to_string(totalChars));
        }

        int endChar = totalChars;
        if (comma != std::string::npos) {
            std::string endStr = trimSpace(range.substr(comma + 1));
            if (!endStr.empty()) {
                try { endChar = std::stoi(endStr); } catch (...) { endChar = totalChars; }
                if (endChar < startChar || endChar > totalChars) endChar = totalChars;
            }
        }

        std::string result;
        for (int i = startChar - 1; i < endChar; ++i) result += runes[i];
        return engine::Result::success("", result);
    }
};

static struct ReadRegistrar {
    ReadRegistrar() { engine::getDefaultRegister().registerCommand("read", std::make_shared<ReadCommand>()); }
} _read_reg;

} // namespace commands
} // namespace aip