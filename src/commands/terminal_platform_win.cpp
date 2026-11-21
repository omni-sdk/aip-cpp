#ifdef _WIN32

#include "commands/terminal_platform.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <thread>
#include <vector>

namespace lep {
namespace commands {

namespace {

std::string createTermTempBat(const std::string& content) {
    char tempDir[MAX_PATH] = {0};
    if (GetTempPathA(MAX_PATH, tempDir) == 0) return "";
    char tempFile[MAX_PATH] = {0};
    if (GetTempFileNameA(tempDir, "TERM", 0, tempFile) == 0) return "";
    std::string batPath = std::string(tempFile) + ".bat";
    FILE* f = fopen(batPath.c_str(), "wb");
    if (!f) {
        DeleteFileA(tempFile);
        return "";
    }
    fwrite(content.data(), 1, content.size(), f);
    fclose(f);
    DeleteFileA(tempFile);
    return batPath;
}

} // namespace

TerminalExecResult terminalExecPlatform(const std::string& cmd,
                                        const std::string& workDir,
                                        int timeoutMs) {
    TerminalExecResult result;

    std::string script = "@echo off\r\n" + cmd + "\r\nexit /b %errorlevel%\r\n";
    std::string batPath = createTermTempBat(script);
    if (batPath.empty()) {
        result.errorMsg = "create temp script failed";
        return result;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE hReadPipe = nullptr, hWritePipe = nullptr;
    if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
        DeleteFileA(batPath.c_str());
        result.errorMsg = "create pipe failed";
        return result;
    }
    SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWritePipe;
    si.hStdError = hWritePipe;

    PROCESS_INFORMATION pi{};
    std::string cmdLine = "cmd.exe /c \"" + batPath + "\"";
    std::vector<char> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back('\0');

    BOOL created = CreateProcessA(nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
                                  CREATE_NO_WINDOW, nullptr,
                                  workDir.empty() ? nullptr : workDir.c_str(),
                                  &si, &pi);
    CloseHandle(hWritePipe);
    if (!created) {
        CloseHandle(hReadPipe);
        DeleteFileA(batPath.c_str());
        result.errorMsg = "create process failed";
        return result;
    }

    result.pid = static_cast<int>(pi.dwProcessId);
    result.ok = true;

    std::string output;
    std::thread reader([&]() {
        char buf[4096];
        DWORD got = 0;
        while (ReadFile(hReadPipe, buf, sizeof(buf), &got, nullptr) && got > 0) {
            output.append(buf, got);
        }
    });

    DWORD waitMs = (timeoutMs > 0) ? static_cast<DWORD>(timeoutMs) : INFINITE;
    DWORD waitRes = WaitForSingleObject(pi.hProcess, waitMs);

    if (waitRes == WAIT_TIMEOUT) {
        result.timeout = true;
        result.errorMsg = "timeout";
        terminalKillProcessTree(static_cast<int>(pi.dwProcessId));
        TerminateProcess(pi.hProcess, 1);
    }

    WaitForSingleObject(pi.hProcess, 2000);
    DWORD exitCode = 0;
    if (GetExitCodeProcess(pi.hProcess, &exitCode)) {
        result.exitCode = static_cast<int>(exitCode);
    }

    reader.join();
    CloseHandle(hReadPipe);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    DeleteFileA(batPath.c_str());

    std::string cleaned;
    cleaned.reserve(output.size());
    for (size_t i = 0; i < output.size(); ++i) {
        if (output[i] == '\r' && i + 1 < output.size() && output[i + 1] == '\n') continue;
        cleaned.push_back(output[i]);
    }
    while (!cleaned.empty() && (cleaned.back() == '\n' || cleaned.back() == '\r')) cleaned.pop_back();
    result.output = cleaned;

    if (result.exitCode != 0 && !result.timeout) {
        result.errorMsg = "exit status " + std::to_string(result.exitCode);
    }
    return result;
}

void terminalKillProcessTree(int pid) {
    if (pid <= 0) return;
    std::string killCmd = "taskkill /T /F /PID " + std::to_string(pid);
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    std::vector<char> buf(killCmd.begin(), killCmd.end());
    buf.push_back('\0');
    if (CreateProcessA(nullptr, buf.data(), nullptr, nullptr, FALSE,
                       CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 3000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
}

} // namespace commands
} // namespace lep

#endif // _WIN32