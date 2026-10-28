#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

class RenameCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string src = params.mainParam;
        std::string dst = params.getString("to");
        if (src.empty()) return engine::Result::error("", "rename: missing source path");
        if (dst.empty()) return engine::Result::error("", "rename: missing destination path (to param)");

        std::string srcPath = engine::resolvePath(src);
        std::string dstPath = engine::resolvePath(dst);

        std::error_code ec;
        if (!fs::exists(srcPath, ec))
            return engine::Result::fileNotFound("", src);

        // 记录源类型
        bool srcIsDir = fs::is_directory(srcPath);

        fs::rename(srcPath, dstPath, ec);
        if (ec) return engine::Result::error("", "rename failed: " + ec.message());

        std::string resultPath = engine::toRelativePath(dstPath);
        // 如果源是目录，结果路径补后缀
        if (srcIsDir && !resultPath.empty() && resultPath.back() != '/' && resultPath.back() != '\\')
            resultPath += "/";
        return engine::Result::success("", resultPath);
    }
};

static struct RenameRegistrar {
    RenameRegistrar() { engine::getDefaultRegister().registerCommand("rename", std::make_shared<RenameCommand>()); }
} _rename_reg;

} // namespace commands
} // namespace aip