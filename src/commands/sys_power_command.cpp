#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/result.h"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace lep {
namespace commands {

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

// 解析延时：支持 ns/us/ms/s/m/h 组合，返回秒数
int parseDelaySeconds(const std::string& s) {
    if (s.empty()) return 0;
    std::string t = trimSpace(s);
    long long totalMs = 0;

    size_t i = 0;
    while (i < t.size()) {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t')) ++i;
        if (i >= t.size()) break;

        long long value = 0;
        bool hasDigit = false;
        while (i < t.size() && t[i] >= '0' && t[i] <= '9') {
            value = value * 10 + (t[i] - '0');
            hasDigit = true;
            ++i;
        }
        if (!hasDigit) return -1;

        std::string unit;
        while (i < t.size() && std::isalpha(static_cast<unsigned char>(t[i]))) {
            unit.push_back(t[i]);
            ++i;
        }

        if (unit == "ns") totalMs += value / 1000000;
        else if (unit == "us") totalMs += value / 1000;
        else if (unit == "ms") totalMs += value;
        else if (unit == "s" || unit.empty()) totalMs += value * 1000;
        else if (unit == "m") totalMs += value * 60 * 1000;
        else if (unit == "h") totalMs += value * 3600 * 1000;
        else return -1;
    }
    return static_cast<int>(totalMs / 1000);
}

int runCommand(const std::string& cmd) {
    int rc = std::system(cmd.c_str());
    return rc;
}

} // namespace

class PowerCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string op = trimSpace(params.mainParam);
        if (op.empty()) {
            return engine::Result::error(
                "", "power: missing operation (lock/sleep/hibernate/shutdown/reboot/cancel)");
        }

        int delaySeconds = 0;
        {
            std::string d = params.getString("delay");
            if (!d.empty()) {
                delaySeconds = parseDelaySeconds(d);
                if (delaySeconds < 0) {
                    return engine::Result::error("", "power: invalid delay format: " + d);
                }
            }
        }

        if (op == "lock") {
#ifdef _WIN32
            runCommand("rundll32.exe user32.dll,LockWorkStation");
#else
            runCommand("loginctl lock-session");
#endif
            return engine::Result::success("", "screen locked");
        }

        if (op == "sleep") {
#ifdef _WIN32
            runCommand("rundll32.exe powrprof.dll,SetSuspendState 0,1,0");
#else
            runCommand("systemctl suspend");
#endif
            return engine::Result::success("", "system sleeping");
        }

        if (op == "hibernate") {
#ifdef _WIN32
            runCommand("shutdown /h");
#else
            runCommand("systemctl hibernate");
#endif
            return engine::Result::success("", "system hibernating");
        }

        if (op == "shutdown") {
#ifdef _WIN32
            std::string cmd = "shutdown /s /t " + std::to_string(delaySeconds);
#else
            std::string cmd = "/sbin/shutdown -h +" + std::to_string(delaySeconds / 60);
#endif
            runCommand(cmd);
            std::string msg = "shutdown initiated";
            if (delaySeconds > 0) msg = "shutdown scheduled in " + std::to_string(delaySeconds) + "s";
            return engine::Result::success("", msg);
        }

        if (op == "reboot") {
#ifdef _WIN32
            std::string cmd = "shutdown /r /t " + std::to_string(delaySeconds);
#else
            std::string cmd = "/sbin/shutdown -r +" + std::to_string(delaySeconds / 60);
#endif
            runCommand(cmd);
            std::string msg = "reboot initiated";
            if (delaySeconds > 0) msg = "reboot scheduled in " + std::to_string(delaySeconds) + "s";
            return engine::Result::success("", msg);
        }

        if (op == "cancel") {
#ifdef _WIN32
            runCommand("shutdown /a");
#else
            runCommand("/sbin/shutdown -c");
#endif
            return engine::Result::success("", "shutdown cancelled");
        }

        return engine::Result::error("", "power: unknown operation: " + op);
    }

    std::string getMeta() const override {
        return R"(## 系统电源
power

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:操作类型[lock|sleep|hibernate|shutdown|reboot|cancel]
delay:可选，延时执行；单位支持 ns/us/ms/s/m/h；仅 shutdown 与 reboot 生效

### 示例
- # 锁屏
power#rt8s5a:lock

- # 睡眠
power#rt8s5a:sleep

- # 延时1分5秒关机
power#rt8s5a:shutdown
delay:1m5s

- # 取消计划电源操作
power#rt8s5a:cancel)";
    }
};

static struct PowerRegistrar {
    PowerRegistrar() {
        auto cmd = std::make_shared<PowerCommand>();
        engine::getDefaultRegister().registerCommand("power", cmd);
        // 保留旧名别名
        engine::getDefaultRegister().registerCommand("sys_power", cmd);
    }
} _power_reg;

} // namespace commands
} // namespace lep