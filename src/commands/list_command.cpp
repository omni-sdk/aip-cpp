#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <sstream>
#include <algorithm>
#include <string>
#include <vector>
#include <iomanip>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

class ListCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) relPath = "./";

        std::string args = params.getString("args");
        bool showAll = (args.find('a') != std::string::npos);
        bool longFormat = (args.find('l') != std::string::npos);

        // 多路径列出
        if (relPath.find('\n') != std::string::npos)
            return listMultiple(relPath, showAll, longFormat);

        return listSingle(relPath, showAll, longFormat);
    }

private:
    engine::Result listSingle(const std::string& relPath, bool showAll, bool longFormat) {
        std::string path = engine::resolvePath(relPath);
        std::error_code ec;
        if (!fs::exists(path, ec)) return engine::Result::error("", "list: path not found: " + relPath);

        std::vector<fs::directory_entry> entries;
        for (const auto& entry : fs::directory_iterator(path, ec)) {
            entries.push_back(entry);
        }
        // 按名称排序
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
            return a.path().filename().string() < b.path().filename().string();
        });

        std::ostringstream result;
        bool first = true;
        for (const auto& entry : entries) {
            std::string name = entry.path().filename().string();
            // 过滤隐藏文件
            if (!showAll && !name.empty() && name[0] == '.') continue;

            if (!first) result << "\n";
            first = false;

            if (entry.is_directory()) name += "/";

            if (longFormat) {
                // 格式：权限 大小 修改时间 名称
                auto perm = entry.is_directory() ? "drwxr-xr-x" : "-rw-r--r--";
                auto size = entry.is_directory() ? 4096 : entry.file_size();
                auto lwt = entry.last_write_time();
                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    lwt - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
                std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
                char timeBuf[20];
                std::strftime(timeBuf, sizeof(timeBuf), "%Y-%m-%d %H:%M", std::localtime(&tt));
                result << perm << " " << std::setw(8) << size << " " << timeBuf << " ";
            }
            result << name;
        }
        return engine::Result::success("", result.str());
    }

    engine::Result listMultiple(const std::string& paths, bool showAll, bool longFormat) {
        std::istringstream iss(paths);
        std::string line;
        std::ostringstream result;
        bool firstBlock = true;

        while (std::getline(iss, line)) {
            size_t f = line.find_first_not_of(" \t\r\n");
            if (f == std::string::npos) continue;
            line = line.substr(f, line.find_last_not_of(" \t\r\n") - f + 1);
            if (line.empty()) continue;

            if (!firstBlock) result << "\n";
            firstBlock = false;
            result << "--- " << line << " ---\n";

            auto res = listSingle(line, showAll, longFormat);
            if (res.data.has_value() && res.data.type() == typeid(std::string))
                result << std::any_cast<std::string>(res.data);
        }

        if (result.str().empty()) return engine::Result::success("", "no paths listed");
        return engine::Result::success("", result.str());
    }
};

static struct ListRegistrar {
    ListRegistrar() { engine::getDefaultRegister().registerCommand("list", std::make_shared<ListCommand>()); }
} _list_reg;

} // namespace commands
} // namespace aip