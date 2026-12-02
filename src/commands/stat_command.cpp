#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

class StatCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) {
            std::string filesBlock = params.getString("files");
            if (!filesBlock.empty())
                return statMultiple(splitLines(filesBlock));
            return engine::Result::error("", "stat: missing path");
        }

        // 检查多行路径
        if (relPath.find('\n') != std::string::npos)
            return statMultiple(splitLines(relPath));

        return statSingle(relPath);
    }

private:
    std::vector<std::string> splitLines(const std::string& s) {
        std::istringstream iss(s);
        std::string line;
        std::vector<std::string> lines;
        while (std::getline(iss, line)) {
            size_t f = line.find_first_not_of(" \t\r\n");
            if (f == std::string::npos) continue;
            line = line.substr(f, line.find_last_not_of(" \t\r\n") - f + 1);
            if (!line.empty()) lines.push_back(line);
        }
        return lines;
    }

    engine::Result statSingle(const std::string& relPath) {
        std::string path = engine::resolvePath(relPath);
        std::error_code ec;
        if (!fs::exists(path, ec))
            return engine::Result::fileNotFound("", relPath);

        auto info = fs::directory_entry(path); // 获取详细信息
        std::ostringstream oss;
        oss << "Name: " << info.path().filename().string() << "\n";
        std::error_code ec2;
        if (info.is_directory(ec2)) {
            oss << "Size: 0 bytes\n";
        } else {
            auto sz = info.file_size(ec2);
            oss << "Size: " << (ec2 ? 0 : sz) << " bytes\n";
        }
        oss << "Mode: " << formatPerms(info) << "\n";
        auto lwt = info.last_write_time(ec2);
        if (ec2) {
            oss << "ModTime: unknown\n";
            oss << "IsDir: " << (info.is_directory(ec2) ? "true" : "false");
            return engine::Result::success("", oss.str());
        }
        auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            lwt - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
        std::time_t tt = std::chrono::system_clock::to_time_t(sctp);
        char buf[30];
        std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", std::localtime(&tt));
        oss << "ModTime: " << buf << "\n";
        oss << "IsDir: " << (info.is_directory() ? "true" : "false");
        return engine::Result::success("", oss.str());
    }

    std::string formatPerms(const fs::directory_entry& entry) {
        std::error_code ecp;
        auto st = entry.status(ecp);
        auto perms = ecp ? fs::perms::none : st.permissions();
        std::string result;
        result += (entry.is_directory(ecp) ? "d" : "-");
        result += (perms & fs::perms::owner_read) != fs::perms::none ? "r" : "-";
        result += (perms & fs::perms::owner_write) != fs::perms::none ? "w" : "-";
        result += (perms & fs::perms::owner_exec) != fs::perms::none ? "x" : "-";
        result += (perms & fs::perms::group_read) != fs::perms::none ? "r" : "-";
        result += (perms & fs::perms::group_write) != fs::perms::none ? "w" : "-";
        result += (perms & fs::perms::group_exec) != fs::perms::none ? "x" : "-";
        result += (perms & fs::perms::others_read) != fs::perms::none ? "r" : "-";
        result += (perms & fs::perms::others_write) != fs::perms::none ? "w" : "-";
        result += (perms & fs::perms::others_exec) != fs::perms::none ? "x" : "-";
        return result;
    }

    engine::Result statMultiple(const std::vector<std::string>& paths) {
        std::ostringstream result;
        bool first = true;
        for (const auto& relPath : paths) {
            if (!first) result << "\n\n";
            first = false;
            result << "--- " << relPath << " ---\n";
            auto res = statSingle(relPath);
            if (res.code == "20" && res.data.has_value() && res.data.type() == typeid(std::string))
                result << std::any_cast<std::string>(res.data);
            else
                result << "Error: " << res.text;
        }
        if (result.str().empty())
            return engine::Result::error("", "stat: no valid files found");
        return engine::Result::success("", result.str());
    }
};

static struct StatRegistrar {
    StatRegistrar() { engine::getDefaultRegister().registerCommand("stat", std::make_shared<StatCommand>()); }
} _stat_reg;

} // namespace commands
} // namespace aip