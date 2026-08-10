#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <fstream>
#include <filesystem>
#include <string>

namespace aip {
namespace commands {

class MakeCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "make: missing path");
        std::string content = params.getString("text");
        bool isDir = !relPath.empty() && (relPath.back() == '/' || relPath.back() == '\\');

        if (isDir) {
            std::string path = engine::resolvePath(relPath);
            std::filesystem::create_directories(path);
            return engine::Result::success("", engine::toRelativePath(path));
        } else {
            std::string path = engine::resolvePath(relPath);
            auto parent = std::filesystem::path(path).parent_path();
            if (!parent.empty()) std::filesystem::create_directories(parent);
            std::ofstream f(path);
            f << content;
            f.close();
            return engine::Result::success("", engine::toRelativePath(path));
        }
    }
};

static struct MakeRegistrar {
    MakeRegistrar() { engine::getDefaultRegister().registerCommand("make", std::make_shared<MakeCommand>()); }
} _make_reg;

} // namespace commands
} // namespace aip