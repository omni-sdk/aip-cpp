#ifdef _WIN32

#include "commands/execute_platform.h"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

namespace aip {
namespace commands {

namespace {

// 创建临时 BAT 文件，返回完整路径；失败返回空串。
std::string createTempBat(const std::string& content) {
    char tempDir[MAX_PATH] = {0};
    DWORD n = GetTempPathA(MAX_PATH, tempDir);
    if (n == 0 || n > MAX_PATH) return "";

    char tempFile[MAX_PATH] = {0};
    if (GetTempFileNameA(tempDir, "AIP", 0, tempFile) == 0) return "";

    // GetTempFileName 创建的是 .tmp，改成 .bat
    std::string tmpPath(tempFile);
    std::string batPath = tmpPath + ".bat";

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

// 读取管道全部内容
void readPipe(HANDLE hRead, std::string& out) {
    char buf[4096];
    DWORD avail = 0;
    while (true) {
        BOOL ok = PeekNamedPipe(hRead, nullptr, 0, nullptr, &avail, nullptr);
        if (!ok) break;
        if (avail == 0) {
            // 检查进程是否已退出
            break;
        }
        DWORD toRead = avail > sizeof(buf) ? static_cast<DWORD>(sizeof(buf)) : avail;
        DWORD got = 0;
        if (!ReadFile(hRead, buf, toRead, &got, nullptr) || got == 0) break;
        out.append(buf, got);
    }
}

} // namespace

PlatformExecResult executePlatform(const std::string& cmd,
                                   const std::string& workDir,
                                   int timeoutMs) {
    PlatformExecResult result;

    // 生成临时 BAT：@echo off + chcp + 命令 + exit /b
    std::string script = "@echo off\r\nchcp 65001 > nul\r\n" + cmd + "\r\nexit /b %errorlevel%\r\n";
    std::string batPath = createTempBat(script);
    if (batPath.empty()) {
        result.errorMsg = "create temp script failed";
        return result;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    sa.lpSecurityDescriptor = nullptr;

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
    si.hStdInput = nullptr;

    PROCESS_INFORMATION pi{};
    std::string cmdLine = "cmd.exe /c \"" + batPath + "\"";
    std::vector<char> cmdBuf(cmdLine.begin(), cmdLine.end());
    cmdBuf.push_back('\0');

    BOOL created = CreateProcessA(
        nullptr, cmdBuf.data(), nullptr, nullptr, TRUE,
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

    // 读取输出（在独立线程中，避免管道缓冲区满导致死锁）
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
        // 终止进程树
        std::string killCmd = "taskkill /T /F /PID " + std::to_string(pi.dwProcessId);
        STARTUPINFOA ksi{};
        ksi.cb = sizeof(ksi);
        ksi.dwFlags = STARTF_USESHOWWINDOW;
        ksi.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION kpi{};
        std::vector<char> kbuf(killCmd.begin(), killCmd.end());
        kbuf.push_back('\0');
        if (CreateProcessA(nullptr, kbuf.data(), nullptr, nullptr, FALSE,
                           CREATE_NO_WINDOW, nullptr, nullptr, &ksi, &kpi)) {
            WaitForSingleObject(kpi.hProcess, 3000);
            CloseHandle(kpi.hProcess);
            CloseHandle(kpi.hThread);
        }
        // 兜底直接终止
        TerminateProcess(pi.hProcess, 1);
    }

    WaitForSingleObject(pi.hProcess, 2000);

    DWORD exitCode = 0;
    if (GetExitCodeProcess(pi.hProcess, &exitCode)) {
        result.exitCode = static_cast<int>(exitCode);
    }

    reader.join();
    CloseHandle(hReadPipe);

    // 去掉 CRLF 末尾
    std::string cleaned;
    cleaned.reserve(output.size());
    for (size_t i = 0; i < output.size(); ++i) {
        if (output[i] == '\r' && i + 1 < output.size() && output[i + 1] == '\n') {
            continue;
        }
        cleaned.push_back(output[i]);
    }
    // 去掉末尾换行
    while (!cleaned.empty() && (cleaned.back() == '\n' || cleaned.back() == '\r')) {
        cleaned.pop_back();
    }
    result.output = cleaned;

    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    DeleteFileA(batPath.c_str());

    if (result.exitCode != 0 && !result.timeout) {
        result.errorMsg = "exit status " + std::to_string(result.exitCode);
    }
    return result;
}

void killProcessTree(int pid) {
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
} // namespace aip

#endif // _WIN32