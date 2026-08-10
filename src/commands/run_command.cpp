#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <fstream>
#include <sstream>

namespace aip {
namespace commands {

class RunCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string filePath = params.mainParam;
        if (filePath.empty()) return engine::Result::error("", "run: missing file path");
        std::string fullPath = engine::resolvePath(filePath);
        std::ifstream f(fullPath);
        if (!f) return engine::Result::fileNotFound("", filePath);
        std::ostringstream oss;
        oss << f.rdbuf();
        f.close();
        auto results = engine::execute(oss.str());
        if (results.empty()) return engine::Result::success("", "run: done");
        return results[0];
    }
};

static struct RunReg { RunReg() { engine::getDefaultRegister().registerCommand("run", std::make_shared<RunCommand>()); } } _run_reg;

} }