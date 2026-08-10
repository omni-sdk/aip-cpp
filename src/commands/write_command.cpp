#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <fstream>
#include <filesystem>

namespace aip {
namespace commands {

class WriteCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "write: missing path");
        std::string content = params.getString("text");
        std::string path = engine::resolvePath(relPath);
        if (!std::filesystem::exists(path)) return engine::Result::fileNotFound("", relPath);
        std::ofstream f(path);
        f << content;
        f.close();
        return engine::Result::success("", engine::toRelativePath(path));
    }
};

static struct WriteRegistrar {
    WriteRegistrar() { engine::getDefaultRegister().registerCommand("write", std::make_shared<WriteCommand>()); }
} _write_reg;

} // namespace commands
} // namespace aip