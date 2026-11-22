#pragma once

#include <string>

namespace aip {
namespace commands {

// execute 指令日志路径生成（相对 workspace）：./logs/execute_{纳秒}.log
std::string genExecuteLogRelPath();

// 追加一行到 execute 日志
void appendExecuteLog(const std::string& relPath, const std::string& line);

// 按 execute_log_max_files 配置清理旧日志
void cleanOldExecuteLogsIfNeeded();

} // namespace commands
} // namespace aip