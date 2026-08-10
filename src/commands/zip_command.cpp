#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <string>
#include <sstream>
#include <filesystem>
#include <atomic>

namespace aip {
namespace commands {

class ZipCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        namespace fs = std::filesystem;
        std::string src = params.mainParam;
        std::string dst = params.getString("to");
        if (src.empty() || dst.empty()) return engine::Result::error("", "zip: missing source or destination");

        std::string fullSrc = engine::resolvePath(src);
        std::string fullDst = engine::resolvePath(dst);
        if (!fs::exists(fullSrc)) return engine::Result::error("", "zip: source not found: " + src);

        std::string format = params.getString("format");
        if (format.empty()) format = "zip";

        // 确保输出目录存在
        fs::path dstPath(fullDst);
        if (dstPath.has_parent_path()) {
            fs::create_directories(dstPath.parent_path());
        }

        std::ostringstream cmd;
#ifdef _WIN32
        // 转换为绝对路径，避免工作目录问题
        std::string absSrc = fs::absolute(fs::path(fullSrc)).string();
        std::string absDst = fs::absolute(fs::path(fullDst)).string();
        if (format == "zip") {
            cmd << "powershell -Command \"Compress-Archive -Path '" << absSrc << "' -DestinationPath '" << absDst << "' -Force\"";
        } else {
            std::string parent = fs::path(absSrc).parent_path().string();
            std::string name = fs::path(absSrc).filename().string();
            if (format == "tar.gz") cmd << "tar -czf \"" << absDst << "\" -C \"" << parent << "\" \"" << name << "\"";
            else if (format == "tar") cmd << "tar -cf \"" << absDst << "\" -C \"" << parent << "\" \"" << name << "\"";
            else if (format == "tar.bz2") cmd << "tar -cjf \"" << absDst << "\" -C \"" << parent << "\" \"" << name << "\"";
            else return engine::Result::error("", "zip: unsupported format on Windows");
        }
#else
        std::string parent = fs::path(fullSrc).parent_path().string();
        std::string name = fs::path(fullSrc).filename().string();
        if (format == "zip") {
            cmd << "zip -r -q";
            std::string pass = params.getString("pass");
            if (!pass.empty()) cmd << " -P " << pass;
            cmd << " '" << fullDst << "' '" << fullSrc << "'";
        } else if (format == "tar") {
            cmd << "tar -cf '" << fullDst << "' -C '" << parent << "' '" << name << "'";
        } else if (format == "tar.gz") {
            cmd << "tar -czf '" << fullDst << "' -C '" << parent << "' '" << name << "'";
        } else if (format == "tar.bz2") {
            cmd << "tar -cjf '" << fullDst << "' -C '" << parent << "' '" << name << "'";
        } else {
            return engine::Result::error("", "zip: unsupported format");
        }
#endif
        static std::atomic<int> ctr{1};
        int n = ctr++;
        std::string id = "_z" + std::to_string(n);
        if (id.size() < 2) id += "xx";
        return engine::executeSingle("execute#" + id + ":" + cmd.str());
    }
};

static struct ZipReg { ZipReg() { engine::getDefaultRegister().registerCommand("zip", std::make_shared<ZipCommand>()); } } _zip_reg;

} }