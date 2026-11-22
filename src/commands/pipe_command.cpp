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

class PipeCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "pipe: missing target path");
        std::string path = engine::resolvePath(relPath);

        std::string subInput = params.getString("text");
        if (subInput.empty()) return engine::Result::error("", "pipe: missing text parameter with commands");

        std::string encodingStr = engine::normalizeEncoding(params.getString("encoding"));
        if (encodingStr.empty()) encodingStr = "utf-8";

        auto results = engine::execute(subInput);
        std::ostringstream oss;
        bool first = true;
        for (const auto& r : results) {
            if (r.code == "20" && r.data.has_value() && r.data.type() == typeid(std::string)) {
                if (!first) oss << "\n";
                oss << std::any_cast<std::string>(r.data);
                first = false;
            }
        }
        std::string content = oss.str();

        std::string encoded;
        std::string errMsg;
        if (!engine::encodeFromUtf8(content, encodingStr, encoded, errMsg)) {
            return engine::Result::error("", "pipe: encoding failed: " + errMsg);
        }

        std::error_code ec;
        auto parent = fs::path(path).parent_path();
        if (!parent.empty() && parent.string() != ".") fs::create_directories(parent, ec);

        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (!f) return engine::Result::error("", "pipe: write file failed");
        f.write(encoded.data(), static_cast<std::streamsize>(encoded.size()));
        if (!f) return engine::Result::error("", "pipe: write file failed");
        f.close();
        return engine::Result::success("", engine::toRelativePath(path));
    }

    std::string getMeta() const override {
        return R"(## 管道写入文件
pipe

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:目标文件路径
text:子指令内容，多行sentry模式
encoding:可选，文件编码[utf8|utf16|utf16le|utf16be|gbk|gb2312|gb18030|big5]，默认utf8

### 示例
- # 执行子指令并将结果写入文件
pipe#p1:./out.txt
text@pblock:
read#r1:./a.txt
read#r2:./b.txt
pblock)";
    }
};

static struct PipeRegistrar {
    PipeRegistrar() { engine::getDefaultRegister().registerCommand("pipe", std::make_shared<PipeCommand>()); }
} _pipe_reg;

} // namespace commands
} // namespace aip