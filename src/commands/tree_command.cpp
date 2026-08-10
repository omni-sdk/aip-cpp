#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <sstream>

namespace aip {
namespace commands {

class TreeCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) relPath = "./";
        std::string path = engine::resolvePath(relPath);
        if (!std::filesystem::exists(path)) return engine::Result::fileNotFound("", relPath);
        std::ostringstream oss;
        oss << relPath << "\n";
        walk(path, "", oss);
        return engine::Result::success("", oss.str());
    }
private:
    void walk(const std::string& dir, const std::string& prefix, std::ostringstream& oss) {
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            std::string name = entry.path().filename().string();
            bool isDir = entry.is_directory();
            oss << prefix << (isDir ? "├── " : "├── ") << name << (isDir ? "/" : "") << "\n";
            if (isDir) walk(entry.path().string(), prefix + "│   ", oss);
        }
    }
};

static struct TreeRegistrar {
    TreeRegistrar() { engine::getDefaultRegister().registerCommand("tree", std::make_shared<TreeCommand>()); }
} _tree_reg;

} // namespace commands
} // namespace aip