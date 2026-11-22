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

// 返回 byte 位置（按 rune 计数）
int byteIdxOfRune(const std::string& line, int targetRunes) {
    int byteIdx = 0;
    int runeCount = 0;
    while (byteIdx < static_cast<int>(line.size()) && runeCount < targetRunes) {
        unsigned char c = static_cast<unsigned char>(line[byteIdx]);
        if (c < 0x80) byteIdx += 1;
        else if ((c & 0xE0) == 0xC0) byteIdx += 2;
        else if ((c & 0xF0) == 0xE0) byteIdx += 3;
        else if ((c & 0xF8) == 0xF0) byteIdx += 4;
        else byteIdx += 1;
        runeCount++;
    }
    return byteIdx;
}

} // namespace

class InsertCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "insert: missing path");
        std::string path = engine::resolvePath(relPath);

        std::string linesParam = params.getString("lines");
        if (linesParam.empty()) return engine::Result::error("", "insert: missing lines parameter");

        std::string text = params.getString("text");
        if (text.empty()) return engine::Result::error("", "insert: missing text parameter");

        std::string encodingStr = engine::normalizeEncoding(params.getString("encoding"));
        if (encodingStr.empty()) encodingStr = "utf-8";

        if (!engine::isEncodingSupported(encodingStr)) {
            return engine::Result::error("", "insert: unsupported encoding: " + encodingStr);
        }

        // 解析 lines 参数：符号 行号[,列号]
        std::string position = "+";
        int lineNum = 0;
        int charPos = -1;
        {
            std::string s = trimSpace(linesParam);
            if (!s.empty() && (s[0] == '+' || s[0] == '-')) {
                position = std::string(1, s[0]);
                s = trimSpace(s.substr(1));
            }
            auto comma = s.find(',');
            if (comma != std::string::npos) {
                std::string linePart = trimSpace(s.substr(0, comma));
                std::string charPart = trimSpace(s.substr(comma + 1));
                if (linePart.empty()) {
                    return engine::Result::error("", "insert: invalid lines parameter, missing line number");
                }
                try { lineNum = std::stoi(linePart); } catch (...) {
                    return engine::Result::error("", "insert: invalid line number in lines parameter");
                }
                if (lineNum < 1) {
                    return engine::Result::error("", "insert: invalid line number in lines parameter");
                }
                if (charPart.empty()) {
                    return engine::Result::error("", "insert: invalid lines parameter, missing column position");
                }
                try { charPos = std::stoi(charPart); } catch (...) {
                    return engine::Result::error("", "insert: invalid column position in lines parameter");
                }
                if (charPos < 0) {
                    return engine::Result::error("", "insert: invalid column position in lines parameter");
                }
            } else {
                if (s.empty()) lineNum = 0;
                else {
                    try { lineNum = std::stoi(s); } catch (...) {
                        return engine::Result::error("", "insert: invalid lines parameter");
                    }
                    if (lineNum < 0) {
                        return engine::Result::error("", "insert: invalid lines parameter");
                    }
                }
            }
        }

        std::string raw;
        std::string errMsg;
        bool exists = readAll(path, raw);

        if (!exists) {
            // 文件不存在：创建并写入内容 + 换行
            std::string encoded;
            if (!engine::encodeFromUtf8(text + "\n", encodingStr, encoded, errMsg)) {
                return engine::Result::error("", "insert: encoding failed: " + errMsg);
            }
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
            if (!writeAll(path, encoded, errMsg)) {
                return engine::Result::error("", "insert: create file failed: " + errMsg);
            }
            return engine::Result::success("", engine::toRelativePath(path));
        }

        std::string content;
        if (!engine::decodeToUtf8(raw, encodingStr, content, errMsg)) {
            return engine::Result::error("", "insert: decode failed: " + errMsg);
        }

        std::vector<std::string> fileLines = splitLinesKeepEmpty(content);
        int totalLines = static_cast<int>(fileLines.size());
        // 去掉末尾因换行产生的空行
        if (totalLines > 0 && fileLines[totalLines - 1].empty()) {
            totalLines--;
            fileLines.pop_back();
        }

        if (charPos >= 0) {
            return insertInLine(path, fileLines, lineNum, charPos, position, text, encodingStr);
        }

        int insertIdx;
        if (position == "+") {
            insertIdx = (lineNum == 0) ? totalLines : lineNum;
        } else {
            insertIdx = (lineNum == 0) ? 0 : lineNum - 1;
        }
        if (insertIdx < 0) insertIdx = 0;
        if (insertIdx > totalLines) {
            insertIdx = (position == "-") ? 0 : totalLines;
        }

        std::vector<std::string> newLines;
        for (int i = 0; i < insertIdx; ++i) newLines.push_back(fileLines[i]);
        {
            std::vector<std::string> textLines = splitLinesKeepEmpty(text);
            // 去掉末尾换行产生的空元素，与 Go 版 strings.Split 对齐
            if (!textLines.empty() && textLines.back().empty() && !text.empty() && text.back() == '\n') {
                textLines.pop_back();
            }
            for (auto& tl : textLines) newLines.push_back(tl);
        }
        for (int i = insertIdx; i < totalLines; ++i) newLines.push_back(fileLines[i]);

        std::string newContent;
        for (size_t i = 0; i < newLines.size(); ++i) {
            if (i > 0) newContent += "\n";
            newContent += newLines[i];
        }

        std::string encoded;
        if (!engine::encodeFromUtf8(newContent, encodingStr, encoded, errMsg)) {
            return engine::Result::error("", "insert: encode failed: " + errMsg);
        }
        if (!writeAll(path, encoded, errMsg)) {
            return engine::Result::error("", "insert: write file failed: " + errMsg);
        }
        return engine::Result::success("", engine::toRelativePath(path));
    }

    std::string getMeta() const override {
        return R"(## 插入内容到文件（只插入内容）
insert

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:目标文件路径
lines:插入位置 ±行号,列号；+行后，-行前，列号可选
text:插入内容，多行sentry模式
encoding:可选，文件编码[utf8|utf16|utf16le|utf16be|gbk|gb2312|gb18030|big5]，默认utf8

### 示例
- # 在第 2 行后插入
insert#ktrs2p:./text.txt
lines:+2
text@kyuo5p:
new text
kyuo5p

- # 在第 2 行前插入
insert#ktrs2p:./text.txt
lines:-2
text@kyuo5p:
new text
kyuo5p

- # 在第 3 行第 10 列前插入
insert#ktrs2p:./text.txt
lines:-3,10
text@kyuo5p:
ok
kyuo5p)";
    }

private:
    engine::Result insertInLine(const std::string& path, const std::vector<std::string>& fileLines,
                                int lineNum, int charPos, const std::string& position,
                                const std::string& text, const std::string& encoding) {
        if (lineNum < 1 || lineNum > static_cast<int>(fileLines.size())) {
            return engine::Result::error("", "insert: line number out of range");
        }

        const std::string& line = fileLines[lineNum - 1];

        int targetRunes = charPos;
        if (position == "-") {
            targetRunes = charPos - 1;
            if (targetRunes < 0) targetRunes = 0;
        }

        int byteIdx = byteIdxOfRune(line, targetRunes);
        std::string before = line.substr(0, byteIdx);
        std::string after = line.substr(byteIdx);

        std::vector<std::string> textLines = splitLinesKeepEmpty(text);
        if (!textLines.empty() && textLines.back().empty() && !text.empty() && text.back() == '\n') {
            textLines.pop_back();
        }

        std::vector<std::string> resultLines;
        for (int i = 0; i < lineNum - 1; ++i) resultLines.push_back(fileLines[i]);

        if (textLines.size() == 1) {
            resultLines.push_back(before + textLines[0] + after);
        } else {
            resultLines.push_back(before + textLines.front());
            for (size_t i = 1; i + 1 < textLines.size(); ++i) resultLines.push_back(textLines[i]);
            resultLines.push_back(textLines.back() + after);
        }

        for (size_t i = lineNum; i < fileLines.size(); ++i) resultLines.push_back(fileLines[i]);

        std::string newContent;
        for (size_t i = 0; i < resultLines.size(); ++i) {
            if (i > 0) newContent += "\n";
            newContent += resultLines[i];
        }

        std::string encoded;
        std::string errMsg;
        if (!engine::encodeFromUtf8(newContent, encoding, encoded, errMsg)) {
            return engine::Result::error("", "insert: encode failed: " + errMsg);
        }
        if (!writeAll(path, encoded, errMsg)) {
            return engine::Result::error("", "insert: write file failed: " + errMsg);
        }
        return engine::Result::success("", engine::toRelativePath(path));
    }
};

static struct InsertRegistrar {
    InsertRegistrar() { engine::getDefaultRegister().registerCommand("insert", std::make_shared<InsertCommand>()); }
} _insert_reg;

} // namespace commands
} // namespace aip