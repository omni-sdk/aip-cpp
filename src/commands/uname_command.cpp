#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/result.h"

#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/utsname.h>
#endif

namespace aip {
namespace commands {

class UnameCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params&) override {
        std::string osName;
        std::string arch;

#ifdef _WIN32
        osName = "windows";
        SYSTEM_INFO si;
        GetNativeSystemInfo(&si);
        switch (si.wProcessorArchitecture) {
            case PROCESSOR_ARCHITECTURE_AMD64: arch = "amd64"; break;
            case PROCESSOR_ARCHITECTURE_INTEL: arch = "386"; break;
            case PROCESSOR_ARCHITECTURE_ARM:   arch = "arm"; break;
            case PROCESSOR_ARCHITECTURE_ARM64: arch = "arm64"; break;
            default:                           arch = "unknown"; break;
        }
#else
        struct utsname buf;
        if (uname(&buf) != 0) return engine::Result::error("", "uname: failed");
        osName = buf.sysname;
        for (auto& c : osName) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        arch = buf.machine;
#endif

        std::string info = "os: " + osName + "\narch: " + arch;
        return engine::Result::success("", info);
    }

    std::string getMeta() const override {
        return R"(## 查看当前系统
uname

### 参数说明
id:参考id规则
sentry:参考sentry规则
无参数。

### 示例
- # 查看当前系统
uname#rt8s5a:)";
    }
};

static struct UnameReg {
    UnameReg() { engine::getDefaultRegister().registerCommand("uname", std::make_shared<UnameCommand>()); }
} _uname_reg;

} // namespace commands
} // namespace aip