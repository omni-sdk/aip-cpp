#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <string>
#include <map>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <sys/wait.h>
#endif

namespace aip {
namespace commands {

class DaemonCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string action = params.mainParam;
        if (action == "list") {
            std::lock_guard<std::mutex> lock(mutex_);
            std::string result;
            for (const auto& [pid, name] : processes_) {
                result += pid + ":" + name + "\n";
            }
            if (!result.empty()) result.pop_back();
            return engine::Result::success("", result);
        }
        if (action == "start") {
            std::string cmd = params.getString("cmd");
            std::string at = params.getString("at");
            if (cmd.empty()) return engine::Result::error("", "daemon: missing cmd");
            std::string workDir = at.empty() ? engine::getWorkspaceRoot() : engine::resolvePath(at);
#ifdef _WIN32
            // 使用 CreateProcess 无窗口启动
            STARTUPINFO si = { sizeof(STARTUPINFO) };
            PROCESS_INFORMATION pi = {};
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            std::string fullCmd = "cmd /c " + cmd;
            if (CreateProcess(nullptr, (LPSTR)fullCmd.c_str(), nullptr, nullptr, FALSE,
                              CREATE_NO_WINDOW, nullptr, workDir.c_str(), &si, &pi)) {
                CloseHandle(pi.hThread);
                std::lock_guard<std::mutex> lock(mutex_);
                std::string pid = std::to_string(pi.dwProcessId);
                processes_[pid] = cmd;
                CloseHandle(pi.hProcess);
                return engine::Result::success("", pid);
            }
            return engine::Result::error("", "daemon: failed to start process");
#else
            pid_t child = fork();
            if (child == 0) {
                chdir(workDir.c_str());
                setsid();
                execl("/bin/sh", "sh", "-c", cmd.c_str(), (char*)nullptr);
                _exit(127);
            } else if (child > 0) {
                std::lock_guard<std::mutex> lock(mutex_);
                std::string pid = std::to_string(child);
                processes_[pid] = cmd;
                return engine::Result::success("", pid);
            }
            return engine::Result::error("", "daemon: fork failed");
#endif
        }
        if (action == "kill") {
            std::string pid = params.getString("pid");
            if (pid.empty()) return engine::Result::error("", "daemon: missing pid");
#ifdef _WIN32
            HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, std::stoul(pid));
            if (h) {
                TerminateProcess(h, 0);
                CloseHandle(h);
            }
#else
            system(("kill -9 " + pid).c_str());
#endif
            std::lock_guard<std::mutex> lock(mutex_);
            processes_.erase(pid);
            return engine::Result::success("", "killed " + pid);
        }
        if (action == "kill-all") {
            std::lock_guard<std::mutex> lock(mutex_);
            for (const auto& [pid, _] : processes_) {
#ifdef _WIN32
                HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, std::stoul(pid));
                if (h) { TerminateProcess(h, 0); CloseHandle(h); }
#else
                system(("kill -9 " + pid).c_str());
#endif
            }
            processes_.clear();
            return engine::Result::success("", "all killed");
        }
        if (action == "status") {
            std::string pid = params.getString("pid");
            if (pid.empty()) return engine::Result::error("", "daemon: missing pid");
            std::lock_guard<std::mutex> lock(mutex_);
            if (processes_.count(pid)) {
#ifdef _WIN32
                HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, std::stoul(pid));
                if (h) { DWORD code; GetExitCodeProcess(h, &code); CloseHandle(h); 
                    return engine::Result::success("", code == STILL_ACTIVE ? "running" : "stopped"); }
                return engine::Result::success("", "not found");
#else
                int ret = system(("kill -0 " + pid).c_str());
                return engine::Result::success("", ret == 0 ? "running" : "stopped");
#endif
            }
            return engine::Result::error("", "daemon: pid not found");
        }
        return engine::Result::error("", "daemon: unknown action: " + action);
    }

private:
    static std::mutex mutex_;
    static std::map<std::string, std::string> processes_;
};

std::mutex DaemonCommand::mutex_;
std::map<std::string, std::string> DaemonCommand::processes_;

static struct DaemonReg { DaemonReg() { engine::getDefaultRegister().registerCommand("daemon", std::make_shared<DaemonCommand>()); } } _daemon_reg;

} }