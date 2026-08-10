#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <sstream>
#include <algorithm>

namespace aip {
namespace commands {

class ListCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) relPath = "./";
        std::string path = engine::resolvePath(relPath);
        if (!std::filesystem::exists(path)) return engine::Result::fileNotFound("", relPath);
        std::ostringstream oss;
        try {
            for (const auto& entry : std::filesystem::directory_iterator(path)) {
                std::string name = entry.path().filename().string();
                if (entry.is_directory()) name += "/";
                oss << name << "\n";
            }
        } catch (...) {
            return engine::Result::error("", "list: directory read failed");
        }
        std::string result = oss.str();
        if (!result.empty()) result.pop_back();
        return engine::Result::success("", result);
    }
};

static struct ListRegistrar {
    ListRegistrar() { engine::getDefaultRegister().registerCommand("list", std::make_shared<ListCommand>()); }
} _list_reg;

} // namespace commands
} // namespace aip