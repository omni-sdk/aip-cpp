#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <string>
#include <sstream>
#include <cstdlib>

namespace aip {
namespace commands {

class ChownCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string file = params.getString("file");
        std::string files = params.getString("files");
        std::string user = params.getString("user");
        std::string group = params.getString("group");
        if (file.empty() && files.empty()) return engine::Result::error("", "chown: missing file parameter");
        std::vector<std::string> paths;
        if (!file.empty()) paths.push_back(engine::resolvePath(file));
        else {
            std::istringstream iss(files);
            std::string line;
            while (std::getline(iss, line)) {
                if (!line.empty()) paths.push_back(engine::resolvePath(line));
            }
        }
#ifdef _WIN32
        return engine::Result::success("", "chown: not supported on Windows");
#else
        for (auto& path : paths) {
            std::string cmd = "chown";
            if (!user.empty()) cmd += " " + user;
            if (!group.empty()) cmd += ":" + group;
            cmd += " '" + path + "'";
            int ret = system(cmd.c_str());
            if (ret != 0) return engine::Result::error("", "chown failed: " + cmd);
        }
        return engine::Result::success("", "chown ok");
#endif
    }
};

static struct ChownReg { ChownReg() { engine::getDefaultRegister().registerCommand("chown", std::make_shared<ChownCommand>()); } } _chown_reg;

} }