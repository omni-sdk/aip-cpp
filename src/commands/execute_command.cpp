#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <cstdio>
#include <memory>
#include <array>
#include <string>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#endif

namespace aip {
namespace commands {

class ExecuteCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string cmd = params.mainParam;
        if (cmd.empty()) return engine::Result::error("", "execute: missing command");
        std::string at = params.getString("at");
        if (at.empty()) at = engine::getWorkspaceRoot();
        std::string workDir = at;
        if (workDir.empty()) workDir = ".";

        std::string result = runCommand(cmd, workDir);
        if (!result.empty() && result.back() == '\n') result.pop_back();
        return engine::Result::success("", result);
    }

private:
    std::string runCommand(const std::string& cmd, const std::string& workDir) {
        std::string output;
#ifdef _WIN32
        std::string fullCmd = "cd /d \"" + workDir + "\" && " + cmd + " 2>&1";
        FILE* pipe = _popen(fullCmd.c_str(), "r");
        if (!pipe) return "execute: failed to start command";
        std::array<char, 1024> buffer;
        while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
            output += buffer.data();
        }
        int ret = _pclose(pipe);
        if (ret != 0) {
            output += "\nexit code: " + std::to_string(ret);
        }
#else
        int pipefd[2];
        if (pipe(pipefd) == -1) return "execute: failed to create pipe";
        pid_t pid = fork();
        if (pid == 0) {
            close(pipefd[0]);
            dup2(pipefd[1], STDOUT_FILENO);
            dup2(pipefd[1], STDERR_FILENO);
            chdir(workDir.c_str());
            execl("/bin/sh", "sh", "-c", cmd.c_str(), (char*)nullptr);
            _exit(127);
        }
        close(pipefd[1]);
        std::array<char, 1024> buffer;
        ssize_t n;
        while ((n = read(pipefd[0], buffer.data(), buffer.size())) > 0) {
            output.append(buffer.data(), n);
        }
        close(pipefd[0]);
        waitpid(pid, nullptr, 0);
#endif
        return output;
    }
};

static struct ExecReg { ExecReg() { engine::getDefaultRegister().registerCommand("execute", std::make_shared<ExecuteCommand>()); } } _exec_reg;

} }