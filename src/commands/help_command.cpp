#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/result.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace lep {
namespace commands {

// help 指令：读取 ./docs 下的文档内容。
class HelpCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string docName = params.mainParam;
        // trim
        {
            size_t f = docName.find_first_not_of(" \t\r\n");
            size_t l = docName.find_last_not_of(" \t\r\n");
            if (f == std::string::npos) docName.clear();
            else docName = docName.substr(f, l - f + 1);
        }
        if (docName.empty()) docName = "help.md";

        // 只允许文件名，禁止目录穿越
        namespace fs = std::filesystem;
        fs::path p(docName);
        docName = p.filename().string();
        if (docName.empty() || docName == ".") {
            return engine::Result::error("", "help: invalid document name");
        }

        std::error_code ec;
        fs::path docsDir = fs::absolute(fs::path("./docs"), ec);
        if (ec) return engine::Result::error("", "help: resolve docs dir failed: " + ec.message());
        fs::path docPath = (docsDir / docName).lexically_normal();

        // 越界检查
        std::string relStr = fs::relative(docPath, docsDir, ec).generic_string();
        if (ec || relStr == ".." || relStr.rfind("../", 0) == 0) {
            return engine::Result::error("", "help: invalid document path");
        }

        std::ifstream f(docPath, std::ios::binary);
        if (!f) {
            engine::Result r = engine::Result::error(
                "", "help: document not found: " + docName, "42");
            return r;
        }
        std::ostringstream oss;
        oss << f.rdbuf();
        f.close();
        return engine::Result::success("", oss.str());
    }

    std::string getMeta() const override {
        return R"(## 帮助文档
help

### 示例
- # 获取LEP帮助文档
help#a1b2:)";
    }
};

static struct HelpRegistrar {
    HelpRegistrar() { engine::getDefaultRegister().registerCommand("help", std::make_shared<HelpCommand>()); }
} _help_reg;

} // namespace commands
} // namespace lep