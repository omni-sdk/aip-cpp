#pragma once

#include <string>

namespace aip {
namespace commands {

// 平台执行结果
struct PlatformExecResult {
    bool ok = false;
    std::string output;
    int exitCode = -1;
    int pid = 0;
    bool timeout = false;
    std::string errorMsg;
};

// 在指定工作目录执行命令，带超时与进程树终止。
// timeoutMs <= 0 表示不设超时。
PlatformExecResult executePlatform(const std::string& cmd,
                                   const std::string& workDir,
                                   int timeoutMs);

// 终止指定 pid 的进程树（超时兜底）。
void killProcessTree(int pid);

} // namespace commands
} // namespace aip