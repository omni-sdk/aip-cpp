#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace aip {
namespace commands {

class ReadCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "read: missing path");
        std::string path = engine::resolvePath(relPath);
        std::ifstream f(path);
        if (!f) return engine::Result::fileNotFound("", relPath);
        std::ostringstream oss;
        oss << f.rdbuf();
        return engine::Result::success("", oss.str());
    }
};

static struct ReadRegistrar {
    ReadRegistrar() { engine::getDefaultRegister().registerCommand("read", std::make_shared<ReadCommand>()); }
} _read_reg;

} // namespace commands
} // namespace aip