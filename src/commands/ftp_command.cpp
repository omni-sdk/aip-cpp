#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include "commands/ftp_client.h"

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
#include <thread>
#include <vector>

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

struct Session {
std::shared_ptr<FtpClient> client;
std::string host;
std::string lastUsed;
};

struct SessionStore {
std::mutex mu;
std::map<std::string, Session> sessions;
};

SessionStore& store() {
static SessionStore s;
return s;
}

std::string ftpLogPath(const std::string& id) {
std::error_code ec;
fs::path dir = fs::path(engine::workspaceDir()) / "logs";
fs::create_directories(dir, ec);
return (dir / ("ftp_" + id + ".log")).string();
}

void appendLog(const std::string& logPath, const std::string& line) {
std::ofstream f(logPath, std::ios::app | std::ios::binary);
if (!f) return;
f << line << "\n";
}

} // namespace

class FtpCommand : public engine::Command, public engine::MetaProvider {
public:
engine::Result execute(const engine::Params& params) override {
std::string sessionID = trimSpace(params.mainParam);

bool hasHost = params.has("host") && !params.getString("host").empty();
if (hasHost) return login(params);

if (sessionID.empty()) return listSessions();

return operation(sessionID, params);
}

std::string getMeta() const override {
return R"(## FTP远程文件管理
ftp

参数说明

id:参考id规则
sentry:参考sentry规则
host:可选，FTP服务地址，登录时使用
port:可选，服务端口，默认21
user:可选，登录账号，匿名登录可不填
pass:可选，登录密码，匿名登录可不填
session:会话ID，已有会话时作为主参数
log:可选，日志读取行范围 start,end
list:可选，获取远程详细文件列表
nlst:可选，仅获取远程文件名列表
cwd:可选，切换远程工作目录
pwd:可选，获取远程当前路径
cdup:可选，切换到远程上级目录
retr:可选，远程文件下载
stor:可选，本地上传文件至远程
async:可选，true开启异步执行，默认关闭
dele:可选，删除远程文件
rnfr:可选，重命名源文件名
rnto:可选，重命名目标文件名
quit:可选，关闭FTP会话

示例


登录远程FTP服务器


ftp#rt8s5a:
host:192.168.0.182
port:21
user:你的账号
pass:你的密码


查看所有活动的会话


ftp#rt8s5a:


获取会话详细文件列表


ftp#rt8s5a:会话ID
list:


仅列出文件名


ftp#rt8s5a:会话ID
nlst:


下载远程文件


ftp#rt8s5a:会话ID
retr:文件名


上传文件


ftp#rt8s5a:会话ID
stor:文件名


退出关闭会话


ftp#rt8s5a:会话ID
quit:)";
}

private:
engine::Result listSessions() {
SessionStore& s = store();
std::lock_guard<std::mutex> lock(s.mu);
if (s.sessions.empty()) return engine::Result::success("", "no active ftp sessions");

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
if (host.empty()) return engine::Result::error("", "ftp: missing host");

int port = 21;
std::string portStr = trimSpace(params.getString("port"));
if (!portStr.empty()) {
try { port = std::stoi(portStr); } catch (...) {
return engine::Result::error("", "ftp: invalid port: " + portStr);
}
if (port <= 0 || port > 65535) {
return engine::Result::error("", "ftp: invalid port: " + portStr);
}
}

std::string user = trimSpace(params.getString("user"));
std::string pass = params.getString("pass");

auto client = std::make_shared<FtpClient>();
std::string errMsg;

if (!client->connect(host, port, errMsg)) {
return engine::Result::error("", "ftp: dial failed: " + errMsg);
}
if (!client->login(user, pass, errMsg)) {
client->quit();
return engine::Result::error("", "ftp: login failed: " + errMsg);
}

std::string id = genSessionID();
std::string logPath = ftpLogPath(id);

std::string userShown = user.empty() ? "anonymous" : user;
appendLog(logPath, "# LOGIN: " + userShown + "@" + host + ":" + std::to_string(port));
appendLog(logPath, "# SESSION_ID: " + id);

if (hasAnyOperation(params)) {
engine::Result opRes = doOperation(client, params, logPath);
client->quit();
appendLog(logPath, "# QUIT: disconnected");
if (opRes.code == "20" && opRes.data.has_value()) {
opRes.data = std::string("session: ") + id + "\n" + anyCastString(opRes.data);
}
return opRes;
}

{
SessionStore& s = store();
std::lock_guard<std::mutex> lock(s.mu);
Session sess;
sess.client = client;
sess.host = host;
sess.lastUsed = nowString();
s.sessions[id] = sess;
}

return engine::Result::success("", id);
}

engine::Result operation(const std::string& id, const engine::Params& params) {
SessionStore& s = store();
std::shared_ptr<FtpClient> client;

{
std::lock_guard<std::mutex> lock(s.mu);
auto it = s.sessions.find(id);
if (it == s.sessions.end()) {
return engine::Result::error("", "ftp: session not found: " + id);
}
client = it->second.client;
it->second.lastUsed = nowString();
}

std::string logPath = ftpLogPath(id);

if (params.has("log")) {
std::string logParam = params.getString("log");
if (logParam.empty()) logParam = "1,50";
return viewLog(logPath, logParam);
}

if (params.has("quit")) {
client->quit();
{
std::lock_guard<std::mutex> lock(s.mu);
s.sessions.erase(id);
}
appendLog(logPath, "# QUIT: disconnected");
return engine::Result::success("", "ftp: disconnected");
}

return doOperation(client, params, logPath);
}

engine::Result doOperation(std::shared_ptr<FtpClient> client, const engine::Params& params,
const std::string& logPath) {
if (params.has("list")) {
std::vector<FtpEntry> entries;
std::string errMsg;
if (!client->list(entries, errMsg)) {
appendLog(logPath, "# LIST: failed - " + errMsg);
return engine::Result::error("", "ftp: list failed: " + errMsg);
}
std::ostringstream out;
for (size_t i = 0; i < entries.size(); ++i) {
if (i > 0) out << "\n";
out << entries[i].type << " " << entries[i].size << " " << entries[i].name;
}
appendLog(logPath, "# LIST: success, " + std::to_string(entries.size()) + " entries");
return engine::Result::success("", out.str());
}

if (params.has("nlst")) {
std::vector<std::string> names;
std::string errMsg;
if (!client->nlst(names, errMsg)) {
appendLog(logPath, "# NLST: failed - " + errMsg);
return engine::Result::error("", "ftp: nlst failed: " + errMsg);
}
std::ostringstream out;
for (size_t i = 0; i < names.size(); ++i) {
if (i > 0) out << "\n";
out << names[i];
}
appendLog(logPath, "# NLST: success, " + std::to_string(names.size()) + " entries");
return engine::Result::success("", out.str());
}

if (params.has("cwd")) {
std::string dir = params.getString("cwd");
if (dir.empty()) return engine::Result::error("", "ftp: cwd missing directory name");
std::string errMsg;
if (!client->cwd(dir, errMsg)) {
appendLog(logPath, "# CWD: failed - " + errMsg);
return engine::Result::error("", "ftp: cwd failed: " + errMsg);
}
appendLog(logPath, "# CWD: " + dir);
return engine::Result::success("", "ftp: cwd to " + dir);
}

if (params.has("pwd")) {
std::string dir;
std::string errMsg;
if (!client->pwd(dir, errMsg)) {
appendLog(logPath, "# PWD: failed - " + errMsg);
return engine::Result::error("", "ftp: pwd failed: " + errMsg);
}
appendLog(logPath, "# PWD: " + dir);
return engine::Result::success("", dir);
}

if (params.has("cdup")) {
std::string errMsg;
if (!client->cdup(errMsg)) {
appendLog(logPath, "# CDUP: failed - " + errMsg);
return engine::Result::error("", "ftp: cdup failed: " + errMsg);
}
appendLog(logPath, "# CDUP: success");
return engine::Result::success("", "ftp: cdup");
}

if (params.has("retr")) {
std::string remote = params.getString("retr");
if (remote.empty()) return engine::Result::error("", "ftp: retr missing file name");

std::string base = remote;
            size_t slash = base.find_last_of('/');
if (slash != std::string::npos) base = base.substr(slash + 1);

std::string localAbs = (fs::path(engine::workspaceDir()) / base).string();
appendLog(logPath, "# RETR: " + remote);

if (params.getString("async") == "true") {
std::string logCopy = logPath;
                std::thread([client, remote, localAbs, logCopy]() {
std::string e;
if (!client->retr(remote, localAbs, e)) {
appendLog(logCopy, "# RETR: failed - " + e);
return;
}
appendLog(logCopy, "# RETR: downloaded " + remote + " to " + localAbs);
}).detach();

engine::Result r = engine::Result::success(
"", "async download started, log: " + logPath);
r.code = "10";
r.text = "async pending";
return r;
}

std::string errMsg;
if (!client->retr(remote, localAbs, errMsg)) {
appendLog(logPath, "# RETR: failed - " + errMsg);
return engine::Result::error("", "ftp: retr failed: " + errMsg);
}
appendLog(logPath, "# RETR: downloaded " + remote + " to " + localAbs);
return engine::Result::success(
"", "ftp: downloaded " + remote + " to " + engine::toRelativePath(localAbs));
}

if (params.has("stor")) {
std::string localRel = params.getString("stor");
if (localRel.empty()) return engine::Result::error("", "ftp: stor missing file name");

std::string localAbs = engine::resolvePath(localRel);
std::string remote = fs::path(localRel).filename().string();
appendLog(logPath, "# STOR: " + localRel);

if (params.getString("async") == "true") {
std::string logCopy = logPath;
                std::thread([client, localAbs, remote, logCopy]() {
std::string e;
if (!client->stor(localAbs, remote, e)) {
appendLog(logCopy, "# STOR: failed - " + e);
return;
}
appendLog(logCopy, "# STOR: uploaded " + remote);
}).detach();

engine::Result r = engine::Result::success(
"", "async upload started, log: " + logPath);
r.code = "10";
r.text = "async pending";
return r;
}

std::string errMsg;
if (!client->stor(localAbs, remote, errMsg)) {
appendLog(logPath, "# STOR: failed - " + errMsg);
return engine::Result::error("", "ftp: stor failed: " + errMsg);
}
appendLog(logPath, "# STOR: uploaded " + remote);
return engine::Result::success("", "ftp: uploaded " + localRel + " as " + remote);
}

if (params.has("dele")) {
std::string remote = params.getString("dele");
if (remote.empty()) return engine::Result::error("", "ftp: dele missing file name");

std::string errMsg;
if (!client->dele(remote, errMsg)) {
appendLog(logPath, "# DELE: " + remote + " - failed - " + errMsg);
return engine::Result::error("", "ftp: dele failed: " + errMsg);
}
appendLog(logPath, "# DELE: " + remote + " - success");
return engine::Result::success("", "ftp: deleted " + remote);
}

if (params.has("rnfr")) {
std::string from = params.getString("rnfr");
std::string to = params.getString("rnto");
if (to.empty()) return engine::Result::error("", "ftp: rnto missing new file name");

std::string errMsg;
if (!client->rename(from, to, errMsg)) {
appendLog(logPath, "# RENAME: " + from + " -> " + to + " - failed - " + errMsg);
return engine::Result::error("", "ftp: rename failed: " + errMsg);
}
appendLog(logPath, "# RENAME: " + from + " -> " + to + " - success");
return engine::Result::success("", "ftp: renamed " + from + " to " + to);
}

return engine::Result::error("", "ftp: unknown operation");
}

bool hasAnyOperation(const engine::Params& params) {
static const char* kOps[] = {"list", "nlst", "cwd", "pwd", "cdup",
"retr", "stor", "dele", "rnfr", "quit", "log"};
for (const char* op : kOps) {
if (params.has(op)) return true;
}
return false;
}

static std::string anyCastString(const std::any& v) {
if (v.type() == typeid(std::string)) return std::any_cast<std::string>(v);
return "";
}

engine::Result viewLog(const std::string& logPath, const std::string& logParam) {
std::ifstream f(logPath, std::ios::binary);
if (!f) return engine::Result::error("", "ftp: log not found");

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

if (!logParam.empty()) {
auto comma = logParam.find(',');
if (comma != std::string::npos) {
try { page = std::stoi(trimSpace(logParam.substr(0, comma))); } catch (...) { page = 1; }
try { size = std::stoi(trimSpace(logParam.substr(comma + 1))); } catch (...) { size = 50; }
} else {
try { page = std::stoi(logParam); } catch (...) { page = 1; }
}
if (page < 1) page = 1;
if (size < 1) size = 50;
}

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

static struct FtpRegistrar {
FtpRegistrar() { engine::getDefaultRegister().registerCommand("ftp", std::make_shared<FtpCommand>()); }
} _ftp_reg;

} // namespace commands
} // namespace lep