#pragma once

#include <string>

namespace lep {
namespace commands {

// terminal 专用的平台执行接口，与 execute_platform 零复用、零依赖。
struct TerminalExecResult {
    bool ok = false;
    std::string output;
    int exitCode = -1;
    int pid = 0;
    bool timeout = false;
    std::string errorMsg;
};

// 在指定工作目录执行命令，带超时与进程树终止。
// timeoutMs <= 0 表示不设超时。
TerminalExecResult terminalExecPlatform(const std::string& cmd,
                                        const std::string& workDir,
                                        int timeoutMs);

// 终止指定 pid 的进程树（超时兜底）。
void terminalKillProcessTree(int pid);

} // namespace commands
} // namespace lep