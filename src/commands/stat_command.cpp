#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <sstream>
#include <iomanip>

namespace aip {
namespace commands {

class StatCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "stat: missing path");
        std::string path = engine::resolvePath(relPath);
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) return engine::Result::fileNotFound("", relPath);
        auto ft = std::filesystem::status(path).type();
        std::ostringstream oss;
        oss << "path:" << relPath << "\n";
        oss << "type:" << (ft == std::filesystem::file_type::directory ? "directory" : "file") << "\n";
        oss << "size:" << std::filesystem::file_size(path) << "\n";
        auto lwt = std::filesystem::last_write_time(path);
        auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            lwt - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
        std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
        oss << "modified:" << std::put_time(std::localtime(&tt), "%Y-%m-%d %H:%M:%S");
        return engine::Result::success("", oss.str());
    }
};

static struct StatRegistrar {
    StatRegistrar() { engine::getDefaultRegister().registerCommand("stat", std::make_shared<StatCommand>()); }
} _stat_reg;

} // namespace commands
} // namespace aip