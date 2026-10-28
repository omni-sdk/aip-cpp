#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <string>
#include <sstream>

namespace aip {
namespace commands {

class ChmodCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string modeStr = params.mainParam;
        if (modeStr.empty()) return engine::Result::error("", "chmod: missing mode");
        std::string file = params.getString("file");
        if (file.empty()) {
            std::string files = params.getString("files");
            if (!files.empty()) {
                std::istringstream iss(files);
                std::string line;
                while (std::getline(iss, line)) {
                    if (line.empty()) continue;
                    std::string fp = engine::resolvePath(line);
                    std::filesystem::permissions(fp, static_cast<std::filesystem::perms>(std::stoi(modeStr, nullptr, 8)), std::filesystem::perm_options::replace);
                }
                return engine::Result::success("", "chmod ok");
            }
            return engine::Result::error("", "chmod: missing file parameter");
        }
        std::string path = engine::resolvePath(file);
        std::error_code ec;
        std::filesystem::permissions(path, static_cast<std::filesystem::perms>(std::stoi(modeStr, nullptr, 8)), ec);
        if (ec) return engine::Result::error("", "chmod: " + ec.message());
        return engine::Result::success("", engine::toRelativePath(path));
    }
};

static struct ChmodReg { ChmodReg() { engine::getDefaultRegister().registerCommand("chmod", std::make_shared<ChmodCommand>()); } } _chmod_reg;
} }