#include "commands/terminal_log.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <vector>

#include "configure/configure.h"
#include "engine/workspace.h"
#include "logger/logger.h"

namespace lep {
namespace commands {

namespace fs = std::filesystem;

std::string genTerminalLogRelPath() {
    auto now = std::chrono::system_clock::now().time_since_epoch();
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
    return "./logs/terminal_" + std::to_string(ns) + ".log";
}

namespace {

std::string termLogsAbsDir() {
    return (fs::path(engine::workspaceDir()) / "logs").string();
}

} // namespace

void appendTerminalLog(const std::string& relPath, const std::string& line) {
    std::error_code ec;
    fs::create_directories(termLogsAbsDir(), ec);
    fs::path abs = fs::path(engine::workspaceDir()) / relPath;
    std::ofstream f(abs.string(), std::ios::app | std::ios::binary);
    if (!f) {
        logger::Warn("terminal: write log failed: %s", abs.string().c_str());
        return;
    }
    f << line << "\n";
}

void cleanOldTerminalLogsIfNeeded() {
    int maxFiles = configure::getInt("execute_log_max_files");
    if (maxFiles <= 0) maxFiles = 100;

    std::error_code ec;
    fs::path dir(termLogsAbsDir());
    if (!fs::exists(dir, ec)) return;

    std::vector<std::string> logFiles;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file()) continue;
        std::string name = entry.path().filename().string();
        if (name.rfind("terminal_", 0) == 0 && name.size() > 4 &&
            name.substr(name.size() - 4) == ".log") {
            logFiles.push_back(name);
        }
    }

    if (static_cast<int>(logFiles.size()) <= maxFiles) return;
    std::sort(logFiles.begin(), logFiles.end());
    int toDelete = static_cast<int>(logFiles.size()) - maxFiles;
    for (int i = 0; i < toDelete; ++i) {
        std::error_code rmEc;
        fs::remove(dir / logFiles[i], rmEc);
    }
}

} // namespace commands
} // namespace lep