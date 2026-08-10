#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>

namespace aip {
namespace commands {

class RenameCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string src = params.mainParam;
        std::string dst = params.getString("to");
        if (src.empty() || dst.empty()) return engine::Result::error("", "rename: missing source or destination");
        std::string srcPath = engine::resolvePath(src);
        std::string dstPath = engine::resolvePath(dst);
        std::error_code ec;
        std::filesystem::rename(srcPath, dstPath, ec);
        if (ec) return engine::Result::error("", "rename failed: " + ec.message());
        return engine::Result::success("", engine::toRelativePath(dstPath));
    }
};

static struct RenameRegistrar {
    RenameRegistrar() { engine::getDefaultRegister().registerCommand("rename", std::make_shared<RenameCommand>()); }
} _rename_reg;

} // namespace commands
} // namespace aip