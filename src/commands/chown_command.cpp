#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <string>
#include <sstream>

namespace aip {
namespace commands {

class ChownCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string file = params.getString("file");
        if (file.empty()) {
            std::string files = params.getString("files");
            if (!files.empty()) {
                std::istringstream iss(files);
                std::string line;
                while (std::getline(iss, line)) {
                    if (line.empty()) continue;
                    std::string fp = engine::resolvePath(line);
#ifdef _WIN32
                    // Windows 不支持 chown
#else
                    std::string user = params.getString("user");
                    std::string group = params.getString("group");
                    std::string cmd = "chown " + user + ":" + group + " '" + fp + "'";
                    system(cmd.c_str());
#endif
                }
                return engine::Result::success("", "chown attempted");
            }
            return engine::Result::error("", "chown: missing file parameter");
        }
        std::string path = engine::resolvePath(file);
#ifdef _WIN32
        return engine::Result::success("", "chown: not supported on Windows");
#else
        std::string user = params.getString("user");
        std::string group = params.getString("group");
        std::string cmd = "chown " + user + ":" + group + " '" + path + "'";
        int ret = system(cmd.c_str());
        if (ret != 0) return engine::Result::error("", "chown failed");
        return engine::Result::success("", engine::toRelativePath(path));
#endif
    }
};

static struct ChownReg { ChownReg() { engine::getDefaultRegister().registerCommand("chown", std::make_shared<ChownCommand>()); } } _chown_reg;
} }