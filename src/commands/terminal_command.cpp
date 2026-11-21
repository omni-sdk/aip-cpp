#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include "commands/terminal_platform.h"
#include "commands/terminal_log.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <thread>

namespace fs = std::filesystem;

namespace lep {
namespace commands {

namespace {

std::string trimTermQuotes(const std::string& s) {
    std::string out = s;
    size_t f = out.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = out.find_last_not_of(" \t\r\n");
    out = out.substr(f, l - f + 1);
    if (out.size() >= 2 &&
        ((out.front() == '"' && out.back() == '"') ||
         (out.front() == '\'' && out.back() == '\''))) {
        out = out.substr(1, out.size() - 2);
    }
    return out;
}

int parseTerminalTimeoutMs(const std::string& s) {
    if (s.empty()) return 30000;
    std::string t = trimTermQuotes(s);
    if (t.empty()) return 30000;

    long long value = 0;
    size_t i = 0;
    bool hasDigit = false;
    while (i < t.size() && t[i] >= '0' && t[i] <= '9') {
        value = value * 10 + (t[i] - '0');
        hasDigit = true;
        ++i;
    }
    if (!hasDigit || value <= 0) return 30000;

    std::string unit = t.substr(i);
    if (unit.empty() || unit == "s") return static_cast<int>(value * 1000);
    if (unit == "ms") return static_cast<int>(value);
    if (unit == "m") return static_cast<int>(value * 60 * 1000);
    if (unit == "h") return static_cast<int>(value * 3600 * 1000);
    return static_cast<int>(value * 1000);
}

std::string terminalNowString() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);
    return std::string(buf);
}

} // namespace

// terminal 指令：基于 os/exec 语义的兜底终端执行器，与 execute 零复用、零关联、零依赖。
class TerminalCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        cleanOldTerminalLogsIfNeeded();

        std::string cmdStr = params.mainParam;
        if (cmdStr.empty()) return engine::Result::error("", "terminal: missing command");

        // 参数 cwd：命令执行目录，基于 workspace 解析，默认 .
        std::string relCwd = trimTermQuotes(params.getString("cwd"));
        if (relCwd.empty()) relCwd = ".";
        std::string workDir = engine::resolveWorkdirPath(relCwd);

        {
            std::error_code ec;
            if (!fs::exists(workDir, ec) || !fs::is_directory(workDir, ec)) {
                return engine::Result::error(
                    "", "terminal: cwd not found or not a directory: " + relCwd);
            }
        }

        int timeoutMs = parseTerminalTimeoutMs(params.getString("timeout"));
        std::string logRelPath = genTerminalLogRelPath();
        bool async = params.getString("async") == "true";

        if (async) return runAsync(cmdStr, workDir, timeoutMs, logRelPath);
        return runSync(cmdStr, workDir, timeoutMs, logRelPath);
    }

    std::string getMeta() const override {
        return R"(## 终端执行指令（execute兜底）
terminal

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:待执行命令
cwd:可选，命令执行目录，基于workspace解析，默认 .
timeout:可选，执行超时，默认30s；支持5ms/10s/1m/1h格式
encoding:可选，输出编码[utf-8|gbk|gb2312|gb18030|big5]，默认utf-8
async:可选，true 开启异步执行，默认false

### 示例
- # 执行单行指令
terminal#rt8s5a:echo hello

- # 指定目录执行
terminal#rt8s5a:go build -o app
cwd:./demo

- # 指定超时时间
terminal#rt8s5a:sleep 10 && echo done
timeout:2s)";
    }

private:
    engine::Result runSync(const std::string& cmd, const std::string& workDir,
                           int timeoutMs, const std::string& logRelPath) {
        appendTerminalLog(logRelPath, "# TERMINAL START: " + terminalNowString());
        appendTerminalLog(logRelPath, "# CMD: " + cmd);
        appendTerminalLog(logRelPath, "# CWD: " + workDir);
        appendTerminalLog(logRelPath, "# ASYNC: false");

        TerminalExecResult r = terminalExecPlatform(cmd, workDir, timeoutMs);

        if (r.timeout) {
            appendTerminalLog(logRelPath,
                              "# TIMEOUT after " + std::to_string(timeoutMs) +
                                  "ms (pid=" + std::to_string(r.pid) + " killed)");
            engine::Result res = engine::Result::error(
                "", "terminal: timeout | " + logRelPath, "50");
            res.data = "terminal: timeout\n" + r.output;
            return res;
        }

        if (r.exitCode != 0) {
            appendTerminalLog(logRelPath, "# ERROR: " + r.errorMsg);
            engine::Result res = engine::Result::error(
                "", "terminal: command failed: " + r.errorMsg + " | " + logRelPath, "52");
            res.data = r.output;
            return res;
        }

        appendTerminalLog(logRelPath, r.output);
        appendTerminalLog(logRelPath, "# EXIT_CODE: 0");
        appendTerminalLog(logRelPath, "# TERMINAL END: " + terminalNowString());

        engine::Result res = engine::Result::success("", r.output);
        res.text = "success | " + logRelPath;
        return res;
    }

    engine::Result runAsync(const std::string& cmd, const std::string& workDir,
                            int timeoutMs, const std::string& logRelPath) {
        appendTerminalLog(logRelPath, "# TERMINAL START: " + terminalNowString());
        appendTerminalLog(logRelPath, "# CMD: " + cmd);
        appendTerminalLog(logRelPath, "# CWD: " + workDir);
        appendTerminalLog(logRelPath, "# ASYNC: true");

        std::thread([cmd, workDir, timeoutMs, logRelPath]() {
            TerminalExecResult r = terminalExecPlatform(cmd, workDir, timeoutMs);
            if (r.timeout) {
                appendTerminalLog(logRelPath, "# TIMEOUT after " + std::to_string(timeoutMs) + "ms");
            } else if (r.exitCode != 0) {
                appendTerminalLog(logRelPath, "# ERROR: " + r.errorMsg);
            } else {
                appendTerminalLog(logRelPath, r.output);
                appendTerminalLog(logRelPath, "# EXIT_CODE: 0");
            }
            appendTerminalLog(logRelPath, "# TERMINAL END: " + terminalNowString());
        }).detach();

        engine::Result res = engine::Result::success("", "async started, log: " + logRelPath);
        res.code = "10";
        res.text = "async pending | " + logRelPath;
        return res;
    }
};

static struct TerminalRegistrar {
    TerminalRegistrar() { engine::getDefaultRegister().registerCommand("terminal", std::make_shared<TerminalCommand>()); }
} _terminal_reg;

} // namespace commands
} // namespace lep