#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <string>
#include <sstream>
#include <filesystem>
#include <atomic>

namespace aip {
namespace commands {

class UnzipCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string src = params.mainParam;
        std::string dst = params.getString("to");
        if (src.empty() || dst.empty()) return engine::Result::error("", "unzip: missing source or destination");
        std::string fullSrc = engine::resolvePath(src);
        std::string fullDst = engine::resolvePath(dst);
        if (!std::filesystem::exists(fullSrc))
            return engine::Result::error("", "unzip: source file not found: " + src);
        std::filesystem::create_directories(fullDst);

        std::ostringstream cmd;
        std::string ext = std::filesystem::path(src).extension().string();
#ifdef _WIN32
        cmd << "powershell -Command \"Expand-Archive -Path '" << fullSrc << "' -DestinationPath '" << fullDst << "' -Force\"";
#else
        if (ext == ".zip") cmd << "unzip -o -q '" << fullSrc << "' -d '" << fullDst << "'";
        else cmd << "unzip -o -q '" << fullSrc << "' -d '" << fullDst << "'";
#endif
        static std::atomic<int> ctr{1};
        int n = ctr++;
        std::string id = "_u" + std::to_string(n);
        if (id.size() < 2) id += "xx";
        return engine::executeSingle("execute#" + id + ":" + cmd.str());
    }
};

static struct UnzipReg { UnzipReg() { engine::getDefaultRegister().registerCommand("unzip", std::make_shared<UnzipCommand>()); } } _unzip_reg;

} }