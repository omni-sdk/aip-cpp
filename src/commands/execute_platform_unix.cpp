#ifndef _WIN32

#include "commands/execute_platform.h"

#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>

#include <chrono>
#include <cstring>
#include <string>
#include <thread>

namespace lep {
namespace commands {

PlatformExecResult executePlatform(const std::string& cmd,
                                   const std::string& workDir,
                                   int timeoutMs) {
    PlatformExecResult result;

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        result.errorMsg = "create pipe failed";
        return result;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        result.errorMsg = "fork failed";
        return result;
    }

    if (pid == 0) {
        // 子进程
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        setpgid(0, 0);
        if (!workDir.empty()) {
            if (chdir(workDir.c_str()) != 0) {
                _exit(127);
            }
        }
        execl("/bin/sh", "sh", "-c", cmd.c_str(), nullptr);
        _exit(127);
    }

    // 父进程
    close(pipefd[1]);
    result.pid = static_cast<int>(pid);
    result.ok = true;

    std::string output;
    std::thread reader([&]() {
        char buf[4096];
        ssize_t got = 0;
        while ((got = read(pipefd[0], buf, sizeof(buf))) > 0) {
            output.append(buf, static_cast<size_t>(got));
        }
    });

    int status = 0;
    bool timeout = false;
    auto start = std::chrono::steady_clock::now();

    while (true) {
        pid_t w = waitpid(pid, &status, WNOHANG);
        if (w == pid) break;
        if (w < 0) break;

        if (timeoutMs > 0) {
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count();
            if (elapsed >= timeoutMs) {
                timeout = true;
                kill(-pid, SIGKILL);
                waitpid(pid, &status, 0);
                break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    reader.join();
    close(pipefd[0]);

    result.timeout = timeout;
    if (timeout) {
        result.errorMsg = "timeout";
    } else if (WIFEXITED(status)) {
        result.exitCode = WEXITSTATUS(status);
        if (result.exitCode != 0) {
            result.errorMsg = "exit status " + std::to_string(result.exitCode);
        }
    }

    while (!output.empty() && (output.back() == '\n' || output.back() == '\r')) {
        output.pop_back();
    }
    result.output = output;
    return result;
}

void killProcessTree(int pid) {
    if (pid <= 0) return;
    kill(-pid, SIGKILL);
}

} // namespace commands
} // namespace lep

#endif // !_WIN32