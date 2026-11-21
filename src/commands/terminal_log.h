#pragma once

#include <string>

namespace lep {
namespace commands {

std::string genTerminalLogRelPath();
void appendTerminalLog(const std::string& relPath, const std::string& line);
void cleanOldTerminalLogsIfNeeded();

} // namespace commands
} // namespace lep