#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <fstream>
#include <filesystem>

namespace aip {
namespace commands {

class AppendCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "append: missing path");
        std::string content = params.getString("text");
        if (content.empty()) return engine::Result::success("", engine::toRelativePath(engine::resolvePath(relPath)));
        std::string path = engine::resolvePath(relPath);
        bool existed = std::filesystem::exists(path);
        std::ofstream f(path, std::ios::app);
        if (!f) return engine::Result::error("", "append: cannot open file");
        if (existed && std::filesystem::file_size(path) > 0) f << "\n";
        f << content;
        f.close();
        return engine::Result::success("", engine::toRelativePath(path));
    }
};

static struct AppendRegistrar {
    AppendRegistrar() { engine::getDefaultRegister().registerCommand("append", std::make_shared<AppendCommand>()); }
} _append_reg;

} // namespace commands
} // namespace aip