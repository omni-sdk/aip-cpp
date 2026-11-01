#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include "commands/execute_platform.h"
#include "commands/execute_log.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <thread>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

namespace {

std::string trimQuotes(const std::string& s) {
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

// 解析 timeout：支持 5ms/10s/1m/1h，也支持纯数字（秒）
int parseTimeoutMs(const std::string& s) {
    if (s.empty()) return 30000;
    std::string t = trimQuotes(s);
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

} // namespace

class ExecuteCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        cleanOldExecuteLogsIfNeeded();

        std::string cmdStr = params.mainParam;
        if (cmdStr.empty()) return engine::Result::error("", "execute: missing command");

        // 参数 cwd：命令执行目录，基于 workspace 解析，默认 .
        std::string relCwd = trimQuotes(params.getString("cwd"));
        if (relCwd.empty()) relCwd = ".";
        std::string workDir = engine::resolveWorkdirPath(relCwd);

        {
            std::error_code ec;
            if (!fs::exists(workDir, ec) || !fs::is_directory(workDir, ec)) {
                return engine::Result::error(
                    "", "execute: cwd not found or not a directory: " + relCwd);
            }
        }

        int timeoutMs = parseTimeoutMs(params.getString("timeout"));
        std::string logRelPath = genExecuteLogRelPath();
        bool async = params.getString("async") == "true";

        if (async) return runAsync(cmdStr, workDir, timeoutMs, logRelPath);
        return runSync(cmdStr, workDir, timeoutMs, logRelPath);
    }

    std::string getMeta() const override {
        return R"(## 执行指令
execute

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:待执行命令（可多行）
cwd:可选，命令执行目录，基于workspace解析，默认 .
timeout:可选，执行超时，默认30s；支持5ms/10s/1m/1h格式
encoding:可选，输出编码[utf-8|gbk|gb2312|gb18030|big5]，默认utf-8
async:可选，true 开启异步执行，默认false

### 示例
- # 执行单行指令
execute#rt8s5a:echo hello

- # 执行多行指令
execute#rt8s5a@X7k2p9:
echo hello
echo world
X7k2p9

- # 指定目录执行
execute#rt8s5a:go build -o app
cwd:./demo

- # 指定超时时间
execute#rt8s5a:sleep 10 && echo done
timeout:2s

- # 异步执行
execute#rt8s5a:go run server.go
cwd:./demo
async:true)";
    }

private:
    engine::Result runSync(const std::string& cmd, const std::string& workDir,
                           int timeoutMs, const std::string& logRelPath) {
        appendExecuteLog(logRelPath, "# TERM START: " + nowString());
        appendExecuteLog(logRelPath, "# CMD: " + cmd);
        appendExecuteLog(logRelPath, "# CWD: " + workDir);
        appendExecuteLog(logRelPath, "# ASYNC: false");

        PlatformExecResult r = executePlatform(cmd, workDir, timeoutMs);

        if (r.timeout) {
            appendExecuteLog(logRelPath, "# TIMEOUT after " + std::to_string(timeoutMs) + "ms (pid=" +
                                            std::to_string(r.pid) + " killed)");
            engine::Result res = engine::Result::error(
                "", "execute: timeout | " + logRelPath, "50");
            res.data = "execute: timeout\n" + r.output;
            return res;
        }

        if (r.exitCode != 0) {
            appendExecuteLog(logRelPath, "# ERROR: " + r.errorMsg);
            engine::Result res = engine::Result::error(
                "", "execute: command failed: " + r.errorMsg + " | " + logRelPath, "52");
            res.data = r.output;
            return res;
        }

        appendExecuteLog(logRelPath, r.output);
        appendExecuteLog(logRelPath, "# EXIT_CODE: 0");
        appendExecuteLog(logRelPath, "# TERM END: " + nowString());

        engine::Result res = engine::Result::success("", r.output);
        res.text = "success | " + logRelPath;
        return res;
    }

    engine::Result runAsync(const std::string& cmd, const std::string& workDir,
                            int timeoutMs, const std::string& logRelPath) {
        appendExecuteLog(logRelPath, "# TERM START: " + nowString());
        appendExecuteLog(logRelPath, "# CMD: " + cmd);
        appendExecuteLog(logRelPath, "# CWD: " + workDir);
        appendExecuteLog(logRelPath, "# ASYNC: true");

        std::thread([cmd, workDir, timeoutMs, logRelPath]() {
            PlatformExecResult r = executePlatform(cmd, workDir, timeoutMs);
            if (r.timeout) {
                appendExecuteLog(logRelPath, "# TIMEOUT after " + std::to_string(timeoutMs) + "ms");
            } else if (r.exitCode != 0) {
                appendExecuteLog(logRelPath, "# ERROR: " + r.errorMsg);
            } else {
                appendExecuteLog(logRelPath, r.output);
                appendExecuteLog(logRelPath, "# EXIT_CODE: 0");
            }
            appendExecuteLog(logRelPath, "# TERM END: " + nowString());
        }).detach();

        engine::Result res = engine::Result::success("", "async started, log: " + logRelPath);
        res.code = "10";
        res.text = "async pending | " + logRelPath;
        return res;
    }

    static std::string nowString() {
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
};

static struct ExecuteRegistrar {
    ExecuteRegistrar() { engine::getDefaultRegister().registerCommand("execute", std::make_shared<ExecuteCommand>()); }
} _execute_reg;

} // namespace commands
} // namespace aip