#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"

#include <chrono>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace aip {
namespace commands {

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

struct DaemonProc {
    int id = 0;
    std::string command;
    std::string status = "running";
    std::chrono::steady_clock::time_point startAt;
    std::chrono::steady_clock::time_point stopAt;
#ifdef _WIN32
    HANDLE handle = nullptr;
#else
    pid_t pid = 0;
#endif
};

struct DaemonStore {
    std::mutex mu;
    int nextId = 0;
    std::map<int, DaemonProc> procs;
};

DaemonStore& store() {
    static DaemonStore s;
    return s;
}

std::string briefCommand(const std::string& cmd) {
    if (cmd.size() <= 60) return cmd;
    return cmd.substr(0, 57) + "...";
}

std::string elapsedString(std::chrono::steady_clock::time_point from,
                          std::chrono::steady_clock::time_point to) {
    auto secs = std::chrono::duration_cast<std::chrono::seconds>(to - from).count();
    if (secs < 0) secs = 0;
    return std::to_string(secs) + "s";
}

void killWindowsProcess(DWORD pid) {
#ifdef _WIN32
    std::string cmd = "taskkill /T /F /PID " + std::to_string(pid);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<char> buf(cmd.begin(), cmd.end());
    buf.push_back('\0');
    if (CreateProcessA(nullptr, buf.data(), nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 3000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
#else
    (void)pid;
#endif
}

} // namespace

class DaemonCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string op = trimSpace(params.mainParam);
        if (op.empty()) {
            return engine::Result::error(
                "", "daemon: missing operation (list/start/kill/kill-all/status)");
        }

        if (op == "list") return listDaemons();
        if (op == "start") return startDaemon(params);
        if (op == "kill") return killDaemons(params);
        if (op == "kill-all") return killAll();
        if (op == "status") return statusDaemon(params);

        return engine::Result::error("", "daemon: unknown operation: " + op);
    }

    std::string getMeta() const override {
        return R"(## 后台进程管理
daemon

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:操作类型[list|start|kill|kill-all|status]
cwd:可选，进程启动工作目录，基于workspace解析
cmd:可选，后台执行命令
pid:可选，单个目标进程ID
pids:可选，多个进程ID，逗号分隔

### 示例
- # 查看所有后台服务
daemon#rt8s5a:list

- # 启动后台进程
daemon#rt8s5a:start
cwd:./demo4
cmd:go run main.go

- # 杀死单个后台进程
daemon#rt8s5a:kill
pid:1

- # 杀死全部后台进程
daemon#rt8s5a:kill-all)";
    }

private:
    engine::Result listDaemons() {
        DaemonStore& s = store();
        std::lock_guard<std::mutex> lock(s.mu);

        auto now = std::chrono::steady_clock::now();
        for (auto it = s.procs.begin(); it != s.procs.end();) {
            if (it->second.status != "running" &&
                std::chrono::duration_cast<std::chrono::seconds>(now - it->second.stopAt).count() > 1) {
                it = s.procs.erase(it);
            } else {
                ++it;
            }
        }

        if (s.procs.empty()) return engine::Result::success("", "No running daemons.");

        std::ostringstream out;
        bool first = true;
        for (const auto& kv : s.procs) {
            if (!first) out << "\n";
            first = false;
            const DaemonProc& p = kv.second;
            std::string timeInfo;
            if (p.status == "running") {
                timeInfo = "Uptime: " + elapsedString(p.startAt, now);
            } else {
                timeInfo = "Duration: " + elapsedString(p.startAt, p.stopAt);
            }
            out << "PID: " << p.id << " | Status: " << p.status
                << " | " << timeInfo << " | Command: " << briefCommand(p.command);
        }
        return engine::Result::success("", out.str());
    }

    engine::Result startDaemon(const engine::Params& params) {
        std::string cmdStr = params.getString("cmd");
        if (cmdStr.empty()) return engine::Result::error("", "daemon: missing cmd to run");

        // 参数 cwd：进程启动工作目录，基于 workspace 解析
        std::string workDir = engine::workspaceDir();
        std::string cwd = params.getString("cwd");
        if (!cwd.empty()) workDir = engine::resolveWorkdirPath(cwd);

#ifdef _WIN32
        std::string fullCmd = "cmd /c " + cmdStr;
        STARTUPINFOA si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;

        PROCESS_INFORMATION pi{};
        std::vector<char> cmdBuf(fullCmd.begin(), fullCmd.end());
        cmdBuf.push_back('\0');

        if (!CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE,
                            CREATE_NO_WINDOW, nullptr, workDir.c_str(), &si, &pi)) {
            return engine::Result::error("", "daemon: failed to start process");
        }

        DaemonStore& s = store();
        std::lock_guard<std::mutex> lock(s.mu);
        int id = ++s.nextId;
        DaemonProc p;
        p.id = id;
        p.command = cmdStr;
        p.status = "running";
        p.startAt = std::chrono::steady_clock::now();
        p.handle = pi.hProcess;
        s.procs[id] = p;

        CloseHandle(pi.hThread);

        std::ostringstream out;
        out << "PID: " << id << " | Status: running | Command: " << briefCommand(cmdStr);
        return engine::Result::success("", out.str());
#else
        pid_t pid = fork();
        if (pid < 0) return engine::Result::error("", "daemon: fork failed");
        if (pid == 0) {
            if (!workDir.empty()) {
                if (chdir(workDir.c_str()) != 0) _exit(127);
            }
            setsid();
            execl("/bin/sh", "sh", "-c", cmdStr.c_str(), (char*)nullptr);
            _exit(127);
        }

        DaemonStore& s = store();
        std::lock_guard<std::mutex> lock(s.mu);
        int id = ++s.nextId;
        DaemonProc p;
        p.id = id;
        p.command = cmdStr;
        p.status = "running";
        p.startAt = std::chrono::steady_clock::now();
        p.pid = pid;
        s.procs[id] = p;

        std::ostringstream out;
        out << "PID: " << id << " | Status: running | Command: " << briefCommand(cmdStr);
        return engine::Result::success("", out.str());
#endif
    }

    engine::Result killDaemons(const engine::Params& params) {
        std::vector<std::string> ids;
        std::string pidStr = params.getString("pid");
        if (!pidStr.empty()) ids.push_back(pidStr);
        std::string pidsStr = params.getString("pids");
        if (!pidsStr.empty()) {
            size_t pos = 0;
            while (pos <= pidsStr.size()) {
                size_t comma = pidsStr.find(',', pos);
                std::string item = (comma == std::string::npos)
                                       ? pidsStr.substr(pos)
                                       : pidsStr.substr(pos, comma - pos);
                item = trimSpace(item);
                if (!item.empty()) ids.push_back(item);
                if (comma == std::string::npos) break;
                pos = comma + 1;
            }
        }
        if (ids.empty()) return engine::Result::error("", "daemon: missing pid or pids to kill");
        return terminate(ids);
    }

    engine::Result killAll() {
        std::vector<std::string> ids;
        {
            DaemonStore& s = store();
            std::lock_guard<std::mutex> lock(s.mu);
            for (const auto& kv : s.procs) ids.push_back(std::to_string(kv.first));
        }
        if (ids.empty()) return engine::Result::success("", "No running daemons to kill.");
        return terminate(ids);
    }

    engine::Result terminate(const std::vector<std::string>& ids) {
        std::vector<std::string> killed;
        std::vector<std::string> errors;

        for (const auto& idStr : ids) {
            int id = 0;
            try { id = std::stoi(trimSpace(idStr)); } catch (...) {
                errors.push_back("invalid pid: " + idStr);
                continue;
            }

            DaemonStore& s = store();
            std::lock_guard<std::mutex> lock(s.mu);
            auto it = s.procs.find(id);
            if (it == s.procs.end()) {
                errors.push_back("pid " + idStr + " not found");
                continue;
            }

            DaemonProc& p = it->second;
            if (p.status == "running") {
#ifdef _WIN32
                if (p.handle) {
                    killWindowsProcess(GetProcessId(p.handle));
                    TerminateProcess(p.handle, 0);
                }
#else
                if (p.pid > 0) {
                    kill(-p.pid, SIGKILL);
                    kill(p.pid, SIGKILL);
                }
#endif
                p.status = "stopped";
                p.stopAt = std::chrono::steady_clock::now();
            }

            s.procs.erase(it);
            killed.push_back("pid " + idStr + " killed");
        }

        std::ostringstream out;
        bool first = true;
        for (const auto& k : killed) {
            if (!first) out << "\n";
            first = false;
            out << k;
        }
        for (const auto& e : errors) {
            if (!first) out << "\n";
            first = false;
            out << e;
        }

        if (killed.empty()) return engine::Result::error("", out.str());
        return engine::Result::success("", out.str());
    }

    engine::Result statusDaemon(const engine::Params& params) {
        std::string pidStr = params.getString("pid");
        if (pidStr.empty()) return engine::Result::error("", "daemon: missing pid");

        int id = 0;
        try { id = std::stoi(trimSpace(pidStr)); } catch (...) {
            return engine::Result::error("", "daemon: invalid pid: " + pidStr);
        }

        DaemonStore& s = store();
        std::lock_guard<std::mutex> lock(s.mu);
        auto it = s.procs.find(id);
        if (it == s.procs.end()) {
            return engine::Result::error("", "daemon: pid " + pidStr + " not found");
        }

        const DaemonProc& p = it->second;
        auto now = std::chrono::steady_clock::now();
        std::string timeInfo = (p.status == "running")
                                   ? "Uptime: " + elapsedString(p.startAt, now)
                                   : "Duration: " + elapsedString(p.startAt, p.stopAt);

        std::ostringstream out;
        out << "PID: " << p.id << " | Status: " << p.status
            << " | " << timeInfo << " | Command: " << briefCommand(p.command);
        return engine::Result::success("", out.str());
    }
};

static struct DaemonRegistrar {
    DaemonRegistrar() { engine::getDefaultRegister().registerCommand("daemon", std::make_shared<DaemonCommand>()); }
} _daemon_reg;

} // namespace commands
} // namespace aip