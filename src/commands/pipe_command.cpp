#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <fstream>
#include <string>

namespace aip {
namespace commands {

class PipeCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "pipe: missing target path");
        std::string subInput = params.getString("text");
        if (subInput.empty()) return engine::Result::error("", "pipe: missing text parameter");

        std::string path = engine::resolvePath(relPath);
        auto parent = std::filesystem::path(path).parent_path();
        if (!parent.empty()) std::filesystem::create_directories(parent);

        auto results = engine::execute(subInput);
        std::ostringstream oss;
        for (const auto& r : results) {
            if (r.code == "20" && r.data.has_value() && r.data.type() == typeid(std::string))
                oss << std::any_cast<std::string>(r.data);
        }

        std::ofstream f(path);
        if (!f) return engine::Result::error("", "pipe: write file failed");
        f << oss.str();
        f.close();
        return engine::Result::success("", engine::toRelativePath(path));
    }
};

static struct PipeReg { PipeReg() { engine::getDefaultRegister().registerCommand("pipe", std::make_shared<PipeCommand>()); } } _pipe_reg;
} }