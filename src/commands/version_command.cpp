#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/result.h"

namespace aip {
namespace commands {

// AIPVersion 当前 AIP 指令引擎版本。
// 后续发布新版本时，仅需修改此处的版本号。
const char* const kAIPVersion = "1.4.6";

class VersionCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params&) override {
        return engine::Result::success("", std::string(kAIPVersion));
    }

    std::string getMeta() const override {
        return R"(## 获取AIP版本
version

### 示例
- # 获取AIP版本
version#a1b2:)";
    }
};

static struct VersionRegistrar {
    VersionRegistrar() { engine::getDefaultRegister().registerCommand("version", std::make_shared<VersionCommand>()); }
} _version_reg;

} // namespace commands
} // namespace aip