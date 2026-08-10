#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <string>
#include <sstream>
#include <filesystem>
#include <atomic>
#include <map>
#include <mutex>

namespace aip {
namespace commands {

class FtpCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string session = params.mainParam;
        if (!params.has("host")) {
            if (session.empty()) return engine::Result::error("", "ftp: missing session id");
            auto it = sessions_.find(session);
            if (it == sessions_.end()) return engine::Result::error("", "ftp: session not found");
            auto& sess = it->second;
            if (params.has("list")) return listFiles(session);
            if (params.has("nlst")) return nlstFiles(session);
            if (params.has("cwd")) { sess.cwd = params.getString("cwd"); return engine::Result::success("", "cwd set"); }
            if (params.has("pwd")) return engine::Result::success("", sess.cwd);
            if (params.has("cdup")) {
                namespace fs = std::filesystem;
                sess.cwd = "/" + fs::path(sess.cwd).parent_path().string();
                return engine::Result::success("", sess.cwd);
            }
            if (params.has("retr")) return downloadFile(session, params.getString("retr"));
            if (params.has("stor")) return uploadFile(session, params.getString("stor"));
            if (params.has("dele")) return deleteRemoteFile(session, params.getString("dele"));
            if (params.has("rnfr") && params.has("rnto")) return renameRemoteFile(session, params.getString("rnfr"), params.getString("rnto"));
            if (params.has("quit")) { sessions_.erase(session); return engine::Result::success("", "session closed"); }
            return engine::Result::error("", "ftp: unknown operation");
        }
        std::string host = params.getString("host");
        std::string user = params.getString("user");
        std::string pass = params.getString("pass");
        std::string port = params.getString("port");
        if (host.empty()) return engine::Result::error("", "ftp: missing host");
        if (port.empty()) port = "21";
        std::string id = std::to_string(nextId_++);
        SessionInfo si;
        si.host = host; si.port = port; si.user = user; si.pass = pass; si.cwd = "/";
        sessions_[id] = si;
        return engine::Result::success("", id);
    }

private:
    struct SessionInfo { std::string host, port, user, pass, cwd; };
    static std::map<std::string, SessionInfo> sessions_;
    static std::mutex mutex_;
    static int nextId_;
    static std::atomic<int> execCtr;

    std::string makeId(const std::string& prefix) {
        int n = execCtr++;
        std::string id = prefix + std::to_string(n);
        if (id.size() < 2) id += "xx";
        return id;
    }

    engine::Result listFiles(const std::string& id) {
        auto& sess = sessions_[id];
        std::ostringstream cmd;
        cmd << "curl -s -u " << sess.user << ":" << sess.pass << " --list-only ftp://" << sess.host << ":" << sess.port << sess.cwd << "/";
        return engine::executeSingle("execute#" + makeId("ft") + ":" + cmd.str());
    }
    engine::Result nlstFiles(const std::string& id) { return listFiles(id); }
    engine::Result downloadFile(const std::string& id, const std::string& remote) {
        auto& sess = sessions_[id];
        std::ostringstream cmd;
        cmd << "curl -s -u " << sess.user << ":" << sess.pass << " -o '" << engine::resolvePath(remote) << "' ftp://" << sess.host << ":" << sess.port << sess.cwd << "/" << remote;
        return engine::executeSingle("execute#" + makeId("ft") + ":" + cmd.str());
    }
    engine::Result uploadFile(const std::string& id, const std::string& local) {
        auto& sess = sessions_[id];
        std::string remoteName = std::filesystem::path(local).filename().string();
        std::ostringstream cmd;
        cmd << "curl -s -u " << sess.user << ":" << sess.pass << " -T '" << engine::resolvePath(local) << "' ftp://" << sess.host << ":" << sess.port << sess.cwd << "/" << remoteName;
        return engine::executeSingle("execute#" + makeId("ft") + ":" + cmd.str());
    }
    engine::Result deleteRemoteFile(const std::string& id, const std::string& remote) {
        auto& sess = sessions_[id];
        std::ostringstream cmd;
        cmd << "curl -s -u " << sess.user << ":" << sess.pass << " -Q \"DELE " << sess.cwd << "/" << remote << "\" ftp://" << sess.host << ":" << sess.port << "/";
        return engine::executeSingle("execute#" + makeId("ft") + ":" + cmd.str());
    }
    engine::Result renameRemoteFile(const std::string& id, const std::string& oldName, const std::string& newName) {
        auto& sess = sessions_[id];
        std::ostringstream cmd;
        cmd << "curl -s -u " << sess.user << ":" << sess.pass << " -Q \"RNFR " << sess.cwd << "/" << oldName << "\" -Q \"RNTO " << sess.cwd << "/" << newName << "\" ftp://" << sess.host << ":" << sess.port << "/";
        return engine::executeSingle("execute#" + makeId("ft") + ":" + cmd.str());
    }
};

std::map<std::string, FtpCommand::SessionInfo> FtpCommand::sessions_;
std::mutex FtpCommand::mutex_;
int FtpCommand::nextId_ = 1;
std::atomic<int> FtpCommand::execCtr{1};

static struct FtpReg { FtpReg() { engine::getDefaultRegister().registerCommand("ftp", std::make_shared<FtpCommand>()); } } _ftp_reg;

} }