#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>

namespace aip {
namespace commands {

class CopyCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string src = params.mainParam;
        std::string dst = params.getString("to");
        if (src.empty() || dst.empty()) return engine::Result::error("", "copy: missing source or destination");
        std::string srcPath = engine::resolvePath(src);
        std::string dstPath = engine::resolvePath(dst);
        std::error_code ec;
        std::filesystem::copy(srcPath, dstPath, std::filesystem::copy_options::recursive, ec);
        if (ec) return engine::Result::error("", "copy failed: " + ec.message());
        return engine::Result::success("", engine::toRelativePath(dstPath));
    }
};

static struct CopyRegistrar {
    CopyRegistrar() { engine::getDefaultRegister().registerCommand("copy", std::make_shared<CopyCommand>()); }
} _copy_reg;

} // namespace commands
} // namespace aip