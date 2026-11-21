#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#pragma comment(lib, "ws2_32.lib")
using ssh_socklen = int;
#define SSH_CLOSE closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
using ssh_socklen = socklen_t;
#define SSH_CLOSE close
#endif

namespace lep {
namespace commands {

namespace fs = std::filesystem;

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

std::string nowString() {
    auto t = std::time(nullptr);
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

std::string genSessionID() {
    static std::mutex mu;
    static unsigned long long counter = 0;
    std::lock_guard<std::mutex> lock(mu);
    ++counter;
    auto now = std::chrono::system_clock::now().time_since_epoch();
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
    unsigned long long v = static_cast<unsigned long long>(ns) ^ (counter * 0x9E3779B97F4A7C15ull);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%08llx", v & 0xFFFFFFFFull);
    return std::string(buf);
}

// SSH 会话：本项目不内置 SSH 协议栈，通过外部 ssh/scp 命令完成连接。
// 会话信息保存在内存中，用于后续 cmd / get / put / rm / rnfr 调用。
struct SshSession {
    std::string id;
    std::string host;
    int port = 22;
    std::string user;
    std::string pass;
    std::string lastUsed;
};

struct SshStore {
    std::mutex mu;
    std::map<std::string, SshSession> sessions;
};

SshStore& sshStore() {
    static SshStore s;
    return s;
}

// 日志路径：workspace/logs/ssh_{id}.log
std::string sshLogPath(const std::string& id) {
    std::error_code ec;
    fs::path dir = fs::path(engine::workspaceDir()) / "logs";
    fs::create_directories(dir, ec);
    return (dir / ("ssh_" + id + ".log")).string();
}

void appendLog(const std::string& logPath, const std::string& line) {
    std::ofstream f(logPath, std::ios::app | std::ios::binary);
    if (!f) return;
    f << line << "\n";
}

// 构造 ssh 命令：非交互执行，禁用主机指纹校验
std::string buildSshCommand(const SshSession& s, const std::string& cmd) {
    std::ostringstream o;
    o << "ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL"
      << " -o ConnectTimeout=10 -p " << s.port
      << " " << s.user << "@" << s.host << " \"" << cmd << "\"";
    return o.str();
}

// 构造 scp 命令
std::string buildScpCommand(const SshSession& s, const std::string& src, const std::string& dst, bool toRemote) {
    std::ostringstream o;
    o << "scp -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL"
      << " -o ConnectTimeout=10 -P " << s.port << " ";
    if (toRemote) {
        o << "\"" << src << "\" " << s.user << "@" << s.host << ":\"" << dst << "\"";
    } else {
        o << s.user << "@" << s.host << ":\"" << src << "\" \"" << dst << "\"";
    }
    return o.str();
}

// 通过 execute 指令执行命令并返回结果
engine::Result runShell(const std::string& shellCmd) {
    engine::Params p;
    p.mainParam = shellCmd;
    auto cmd = engine::getDefaultRegister().get("execute");
    if (!cmd) return engine::Result::error("", "ssh: execute command not available");
    return cmd->execute(p);
}

} // namespace

class SshCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string sessionID = trimSpace(params.mainParam);
        bool hasHost = params.has("host") && !params.getString("host").empty();

        if (hasHost) return login(params);
        if (sessionID.empty()) return listSessions();
        return operation(sessionID, params);
    }

    std::string getMeta() const override {
        return R"(## SSH远程管理
ssh

### 参数说明
id:参考id规则
sentry:参考sentry规则
host:可选，SSH服务地址，登录时使用
port:可选，服务端口，默认22
user:可选，登录账号
pass:可选，登录密码
session:会话ID，已有会话时作为主参数
timeout:可选，执行超时时间，默认30（秒）
cmd:可选，远程执行指令，单行或多行sentry模式
async:可选，true开启异步执行，默认关闭
log:可选，读取会话日志范围 start,end
recurse:可选，true开启递归，用于上传下载
get:可选，远程下载文件，多行sentry模式
put:可选，本地上传文件，多行sentry模式
to:可选，上传下载目标路径，多行sentry模式
rm:可选，删除远程文件，多行sentry模式
rnfr:可选，远程重命名源路径
rnto:可选，远程重命名目标路径
quit:可选，关闭SSH会话

### 示例
- # 登录SSH服务器，登录后返回会话ID
ssh#rt8s5a:
host:192.168.0.182
port:22
user:你的账号
pass:你的密码

- # 查看所有活动的会话
ssh#rt8s5a:

- # 会话内执行指令
ssh#rt8s5a:会话id
timeout:30
cmd:单行指令

- # 查看会话日志1-10条
ssh#rt8s5a:会话id
log:1,10

- # 退出关闭会话
ssh#rt8s5a:会话id
quit:)";
    }

private:
    engine::Result listSessions() {
        SshStore& s = sshStore();
        std::lock_guard<std::mutex> lock(s.mu);
        if (s.sessions.empty()) return engine::Result::success("", "no active ssh sessions");

        std::ostringstream out;
        bool first = true;
        for (const auto& kv : s.sessions) {
            if (!first) out << "\n";
            first = false;
            out << kv.first << " -> " << kv.second.host
                << " (last: " << kv.second.lastUsed << ")";
        }
        return engine::Result::success("", out.str());
    }

    engine::Result login(const engine::Params& params) {
        std::string host = trimSpace(params.getString("host"));
        if (host.empty()) return engine::Result::error("", "ssh: missing host");

        int port = 22;
        std::string portStr = trimSpace(params.getString("port"));
        if (!portStr.empty()) {
            try { port = std::stoi(portStr); } catch (...) {
                return engine::Result::error("", "ssh: invalid port: " + portStr);
            }
            if (port <= 0 || port > 65535) {
                return engine::Result::error("", "ssh: invalid port: " + portStr);
            }
        }

        std::string user = trimSpace(params.getString("user"));
        std::string pass = params.getString("pass");

        // 通过一次远端命令验证连通性与凭据
        SshSession probe;
        probe.host = host;
        probe.port = port;
        probe.user = user;
        probe.pass = pass;

        std::string verifyCmd = "echo lep_ssh_probe";
        std::string fullCmd = buildSshCommand(probe, verifyCmd);
        engine::Result r = runShell(fullCmd);
        if (r.code != "20") {
            return engine::Result::error("", "ssh: dial failed: " + r.text);
        }

        std::string id = genSessionID();
        std::string logPath = sshLogPath(id);
        appendLog(logPath, "# LOGIN: " + user + "@" + host + ":" + std::to_string(port));
        appendLog(logPath, "# SESSION_ID: " + id);

        SshSession sess;
        sess.id = id;
        sess.host = host;
        sess.port = port;
        sess.user = user;
        sess.pass = pass;
        sess.lastUsed = nowString();

        {
            SshStore& s = sshStore();
            std::lock_guard<std::mutex> lock(s.mu);
            s.sessions[id] = sess;
        }

        return engine::Result::success("", id);
    }

    engine::Result operation(const std::string& id, const engine::Params& params) {
        SshSession sess;
        {
            SshStore& s = sshStore();
            std::lock_guard<std::mutex> lock(s.mu);
            auto it = s.sessions.find(id);
            if (it == s.sessions.end()) {
                return engine::Result::error("", "ssh: session not found: " + id);
            }
            sess = it->second;
            it->second.lastUsed = nowString();
        }

        std::string logPath = sshLogPath(id);

        // 日志
        if (params.has("log")) {
            std::string lp = params.getString("log");
            if (lp.empty()) lp = "1,50";
            return viewLog(logPath, lp);
        }

        // 退出
        if (params.has("quit")) {
            {
                SshStore& s = sshStore();
                std::lock_guard<std::mutex> lock(s.mu);
                s.sessions.erase(id);
            }
            appendLog(logPath, "# QUIT: disconnected");
            return engine::Result::success("", "ssh: disconnected from " + sess.host);
        }

        // 文件操作
        if (params.has("get") || params.has("put") || params.has("rm") || params.has("rnfr")) {
            return fileOps(sess, params, logPath);
        }

        // 远程命令
        std::string cmdStr = params.getString("cmd");
        if (cmdStr.empty()) return engine::Result::error("", "ssh: missing cmd");

        appendLog(logPath, "# EXEC START: " + nowString());
        appendLog(logPath, "# CMD: " + cmdStr);

        std::string fullCmd = buildSshCommand(sess, cmdStr);
        engine::Result r = runShell(fullCmd);

        if (r.code == "20") {
            appendLog(logPath, "# EXIT_CODE: 0");
            appendLog(logPath, "# EXEC END: " + nowString());
        } else {
            appendLog(logPath, "# ERROR: " + r.text);
            appendLog(logPath, "# EXEC END: " + nowString());
        }
        return r;
    }

    engine::Result fileOps(const SshSession& sess, const engine::Params& params,
                           const std::string& logPath) {
        // 删除
        if (params.has("rm")) {
            std::string remote = params.getString("rm");
            if (remote.empty()) return engine::Result::error("", "ssh: rm missing remote path");
            std::string fullCmd = buildSshCommand(sess, "rm -f \"" + remote + "\"");
            engine::Result r = runShell(fullCmd);
            appendLog(logPath, "# RM: " + remote + " - " + (r.code == "20" ? "success" : "failed"));
            if (r.code != "20") return engine::Result::error("", "ssh: rm failed: " + r.text);
            return engine::Result::success("", "ssh: removed " + remote);
        }

        // 重命名
        if (params.has("rnfr")) {
            std::string from = params.getString("rnfr");
            std::string to = params.getString("rnto");
            if (to.empty()) return engine::Result::error("", "ssh: rnto missing new path");
            std::string fullCmd = buildSshCommand(sess, "mv \"" + from + "\" \"" + to + "\"");
            engine::Result r = runShell(fullCmd);
            appendLog(logPath, "# RENAME: " + from + " -> " + to + " - " +
                                    (r.code == "20" ? "success" : "failed"));
            if (r.code != "20") return engine::Result::error("", "ssh: rename failed: " + r.text);
            return engine::Result::success("", "ssh: renamed " + from + " to " + to);
        }

        // 下载
        if (params.has("get")) {
            std::string remote = trimSpace(params.getString("get"));
            if (remote.empty()) return engine::Result::error("", "ssh: get missing remote path");

            std::string base = remote;
            size_t slash = base.find_last_of('/');
            if (slash != std::string::npos) base = base.substr(slash + 1);

            std::string to = trimSpace(params.getString("to"));
            std::string localRel = to.empty() ? base : to;
            std::string localAbs = engine::resolvePath(localRel);

            std::error_code ec;
            fs::create_directories(fs::path(localAbs).parent_path(), ec);

            std::string fullCmd = buildScpCommand(sess, remote, localAbs, false);
            engine::Result r = runShell(fullCmd);

            appendLog(logPath, "# GET: " + remote + " -> " + localAbs + " - " +
                                    (r.code == "20" ? "success" : "failed"));
            if (r.code != "20") return engine::Result::error("", "ssh: get failed: " + r.text);
            return engine::Result::success(
                "", "ssh: downloaded " + remote + " to " + engine::toRelativePath(localAbs));
        }

        // 上传
        if (params.has("put")) {
            std::string localRel = trimSpace(params.getString("put"));
            if (localRel.empty()) return engine::Result::error("", "ssh: put missing local path");

            std::string localAbs = engine::resolvePath(localRel);
            std::error_code ec;
            if (!fs::exists(localAbs, ec)) {
                return engine::Result::error("", "ssh: local file not found: " + localRel);
            }

            std::string to = trimSpace(params.getString("to"));
            std::string remote = to.empty() ? fs::path(localRel).filename().string() : to;

            std::string fullCmd = buildScpCommand(sess, localAbs, remote, true);
            engine::Result r = runShell(fullCmd);

            appendLog(logPath, "# PUT: " + localAbs + " -> " + remote + " - " +
                                    (r.code == "20" ? "success" : "failed"));
            if (r.code != "20") return engine::Result::error("", "ssh: put failed: " + r.text);
            return engine::Result::success("", "ssh: uploaded " + localRel + " to " + remote);
        }

        return engine::Result::error("", "ssh: unknown file operation");
    }

    engine::Result viewLog(const std::string& logPath, const std::string& logParam) {
        std::ifstream f(logPath, std::ios::binary);
        if (!f) return engine::Result::error("", "ssh: log not found");

        std::vector<std::string> lines;
        std::string line;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            lines.push_back(line);
        }
        f.close();

        int total = static_cast<int>(lines.size());
        int page = 1;
        int size = 50;

        auto comma = logParam.find(',');
        if (comma != std::string::npos) {
            try { page = std::stoi(trimSpace(logParam.substr(0, comma))); } catch (...) { page = 1; }
            try { size = std::stoi(trimSpace(logParam.substr(comma + 1))); } catch (...) { size = 50; }
        } else {
            try { page = std::stoi(logParam); } catch (...) { page = 1; }
        }
        if (page < 1) page = 1;
        if (size < 1) size = 50;

        int start = (page - 1) * size;
        if (start >= total) {
            return engine::Result::success(
                "", "page " + std::to_string(page) + " out of range (total lines: " +
                        std::to_string(total) + ", pages: " +
                        std::to_string((total + size - 1) / size) + ")");
        }
        int end = std::min(start + size, total);

        std::ostringstream out;
        out << "page: " << page << ", size: " << size << ", total_lines: " << total
            << ", pages: " << (total + size - 1) / size << "\n";
        for (int i = start; i < end; ++i) {
            if (i > start) out << "\n";
            out << lines[i];
        }
        return engine::Result::success("", out.str());
    }
};

static struct SshRegistrar {
    SshRegistrar() { engine::getDefaultRegister().registerCommand("ssh", std::make_shared<SshCommand>()); }
} _ssh_reg;

} // namespace commands
} // namespace lep