#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>

namespace aip {
namespace commands {

class MoveCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string src = params.mainParam;
        std::string dst = params.getString("to");
        if (src.empty() || dst.empty()) return engine::Result::error("", "move: missing source or destination");
        std::string srcPath = engine::resolvePath(src);
        std::string dstPath = engine::resolvePath(dst);
        std::error_code ec;
        std::filesystem::rename(srcPath, dstPath, ec);
        if (ec) return engine::Result::error("", "move failed: " + ec.message());
        return engine::Result::success("", engine::toRelativePath(dstPath));
    }
};

static struct MoveRegistrar {
    MoveRegistrar() { engine::getDefaultRegister().registerCommand("move", std::make_shared<MoveCommand>()); }
} _move_reg;

} // namespace commands
} // namespace aip