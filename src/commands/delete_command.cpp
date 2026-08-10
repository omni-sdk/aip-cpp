#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>

namespace aip {
namespace commands {

class DeleteCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "delete: missing path");
        std::string path = engine::resolvePath(relPath);
        if (!std::filesystem::exists(path)) return engine::Result::fileNotFound("", relPath);
        std::filesystem::remove_all(path);
        return engine::Result::success("", engine::toRelativePath(path));
    }
};

static struct DeleteRegistrar {
    DeleteRegistrar() { engine::getDefaultRegister().registerCommand("delete", std::make_shared<DeleteCommand>()); }
} _delete_reg;

} // namespace commands
} // namespace aip