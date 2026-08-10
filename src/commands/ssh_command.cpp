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

class SshCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string session = params.mainParam;
        if (!params.has("host")) {
            if (session.empty()) return engine::Result::error("", "ssh: missing session id");
            auto it = sessions_.find(session);
            if (it == sessions_.end()) return engine::Result::error("", "ssh: session not found");
            auto& sess = it->second;
            if (params.has("cmd")) return runCommand(session, params.getString("cmd"));
            if (params.has("quit")) { sessions_.erase(session); return engine::Result::success("", "session closed"); }
            if (params.has("get")) {
                std::string remote = params.getString("get");
                std::string local = params.getString("to");
                if (local.empty()) local = std::filesystem::path(remote).filename().string();
                return downloadFile(session, remote, local);
            }
            if (params.has("put")) {
                std::string local = params.getString("put");
                std::string remote = params.getString("to");
                if (remote.empty()) remote = std::filesystem::path(local).filename().string();
                return uploadFile(session, local, remote);
            }
            if (params.has("rm")) return deleteRemoteFile(session, params.getString("rm"));
            if (params.has("rnfr") && params.has("rnto")) return renameRemoteFile(session, params.getString("rnfr"), params.getString("rnto"));
            return engine::Result::error("", "ssh: unknown operation");
        }
        std::string host = params.getString("host");
        std::string user = params.getString("user");
        std::string pass = params.getString("pass");
        std::string port = params.getString("port");
        if (host.empty()) return engine::Result::error("", "ssh: missing host");
        if (port.empty()) port = "22";
        std::string id = std::to_string(nextId_++);
        SessionInfo si;
        si.host = host; si.port = port; si.user = user; si.pass = pass;
        sessions_[id] = si;
        return engine::Result::success("", id);
    }

private:
    struct SessionInfo { std::string host, port, user, pass; };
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

    engine::Result runCommand(const std::string& id, const std::string& cmd) {
        auto& sess = sessions_[id];
        std::ostringstream full;
        full << "sshpass -p '" << sess.pass << "' ssh -o StrictHostKeyChecking=no -p " << sess.port << " " << sess.user << "@" << sess.host << " '" << cmd << "'";
        return engine::executeSingle("execute#" + makeId("sh") + ":" + full.str());
    }
    engine::Result downloadFile(const std::string& id, const std::string& remote, const std::string& local) {
        auto& sess = sessions_[id];
        std::ostringstream cmd;
        cmd << "sshpass -p '" << sess.pass << "' scp -o StrictHostKeyChecking=no -P " << sess.port << " " << sess.user << "@" << sess.host << ":" << remote << " " << engine::resolvePath(local);
        return engine::executeSingle("execute#" + makeId("sh") + ":" + cmd.str());
    }
    engine::Result uploadFile(const std::string& id, const std::string& local, const std::string& remote) {
        auto& sess = sessions_[id];
        std::ostringstream cmd;
        cmd << "sshpass -p '" << sess.pass << "' scp -o StrictHostKeyChecking=no -P " << sess.port << " " << engine::resolvePath(local) << " " << sess.user << "@" << sess.host << ":" << remote;
        return engine::executeSingle("execute#" + makeId("sh") + ":" + cmd.str());
    }
    engine::Result deleteRemoteFile(const std::string& id, const std::string& remote) {
        return runCommand(id, "rm -f " + remote);
    }
    engine::Result renameRemoteFile(const std::string& id, const std::string& oldName, const std::string& newName) {
        return runCommand(id, "mv " + oldName + " " + newName);
    }
};

std::map<std::string, SshCommand::SessionInfo> SshCommand::sessions_;
std::mutex SshCommand::mutex_;
int SshCommand::nextId_ = 1;
std::atomic<int> SshCommand::execCtr{1};

static struct SshReg { SshReg() { engine::getDefaultRegister().registerCommand("ssh", std::make_shared<SshCommand>()); } } _ssh_reg;

} }