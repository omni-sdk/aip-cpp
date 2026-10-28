#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/encoding.h"
#include "engine/workspace.h"
#include "engine/result.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

namespace {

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

} // namespace

class AppendCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "append: missing path");

        std::string path = engine::resolvePath(relPath);
        std::string content = params.getString("text");
        std::string encodingStr = engine::normalizeEncoding(params.getString("encoding"));
        if (encodingStr.empty()) encodingStr = "utf-8";

        if (!engine::isEncodingSupported(encodingStr)) {
            return engine::Result::error("", "append encoding failed: unsupported encoding: " + encodingStr);
        }

        if (content.empty()) {
            return engine::Result::success("", engine::toRelativePath(path));
        }

        std::string existing;
        {
            std::string raw;
            if (readAll(path, raw)) {
                std::string errMsg;
                std::string decoded;
                if (engine::decodeToUtf8(raw, encodingStr, decoded, errMsg)) {
                    existing = decoded;
                }
            }
        }

        std::string newContent = existing;
        if (!newContent.empty()) newContent += "\n";
        newContent += content;

        std::string encoded;
        std::string errMsg;
        if (!engine::encodeFromUtf8(newContent, encodingStr, encoded, errMsg)) {
            return engine::Result::error("", "append encoding failed: " + errMsg);
        }
        if (!writeAll(path, encoded, errMsg)) {
            return engine::Result::error("", "append write failed: " + errMsg);
        }
        return engine::Result::success("", engine::toRelativePath(path));
    }

    std::string getMeta() const override {
        return R"(## 追加内容到文件末尾
append

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:目标文件路径
text:追加内容，多行sentry模式
encoding:可选，文件编码[utf8|utf16|utf16le|utf16be|gbk|gb2312|gb18030|big5]，默认utf8

### 示例
- # 追加内容
append#ktrs2p:./hello.txt
text@kyuo2p:
this is new add content
kyuo2p)";
    }
};

static struct AppendRegistrar {
    AppendRegistrar() { engine::getDefaultRegister().registerCommand("append", std::make_shared<AppendCommand>()); }
} _append_reg;

} // namespace commands
} // namespace aip