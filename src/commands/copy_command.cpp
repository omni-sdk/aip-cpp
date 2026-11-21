#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace lep {
namespace commands {

class CopyCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string src = params.mainParam;
        std::string dst = params.getString("to");
        if (src.empty() || dst.empty()) return engine::Result::error("", "copy: missing source or destination");

        // 批量复制
        if (src.find('\n') != std::string::npos)
            return copyMultiple(src, dst);

        return copySingle(src, dst);
    }

private:
    engine::Result copySingle(const std::string& src, const std::string& dst) {
        std::string srcPath = engine::resolvePath(src);
        std::string dstPath = engine::resolvePath(dst);
        std::error_code ec;
        fs::copy(srcPath, dstPath, fs::copy_options::recursive, ec);
        if (ec) return engine::Result::error("", "copy failed: " + ec.message());
        return engine::Result::success("", engine::toRelativePath(dstPath));
    }

    engine::Result copyMultiple(const std::string& srcs, const std::string& dstDir) {
        std::istringstream iss(srcs);
        std::string line;
        std::vector<std::string> results;
        std::string dstPath = engine::resolvePath(dstDir);

        while (std::getline(iss, line)) {
            size_t f = line.find_first_not_of(" \t\r\n");
            if (f == std::string::npos) continue;
            line = line.substr(f, line.find_last_not_of(" \t\r\n") - f + 1);
            if (line.empty()) continue;

            std::string srcPath = engine::resolvePath(line);
            fs::path srcFile(line);
            fs::path fullDst = fs::path(dstPath) / srcFile.filename();

            std::error_code ec;
            fs::copy(srcPath, fullDst.string(), fs::copy_options::recursive, ec);
            if (ec) {
                results.push_back("copy failed: " + line + " - " + ec.message());
            } else {
                results.push_back(engine::toRelativePath(fullDst.string()));
            }
        }

        if (results.empty()) return engine::Result::success("", "no files copied");
        std::ostringstream joined;
        for (size_t i = 0; i < results.size(); i++) {
            if (i > 0) joined << "\n";
            joined << results[i];
        }
        return engine::Result::success("", joined.str());
    }
};

static struct CopyRegistrar {
    CopyRegistrar() { engine::getDefaultRegister().registerCommand("copy", std::make_shared<CopyCommand>()); }
} _copy_reg;

} // namespace commands
} // namespace lep