#include "ws_handler.h"
#include "ws_proto.h"
#include "ws_pool.h"
#include "ws_json.h"
#include "engine/global.h"
#include "engine/marshal.h"
#include "engine/truncate.h"
#include "configure/configure.h"
#include <thread>
#include <ctime>

#ifdef _WIN32
    #include <winsock2.h>
#else
    #include <sys/socket.h>
#endif

namespace ws_handler {

std::string handshake(const std::string& req) {
    auto kp = req.find("Sec-WebSocket-Key: ");
    if (kp == std::string::npos) return "";
    kp += 19;
    auto ke = req.find("\r\n", kp);
    std::string key = req.substr(kp, ke - kp);
    while (!key.empty() && key.back() == ' ') key.pop_back();
    std::string magic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    std::string sha1Hex = sha1::hash(key + magic);
    std::string sha1Bin;
    for (size_t i = 0; i < sha1Hex.length(); i += 2)
        sha1Bin += (char)strtol(sha1Hex.substr(i, 2).c_str(), nullptr, 16);
    std::string accept = base64::encode(sha1Bin);
    std::string connID;
    auto pp = req.find("Sec-WebSocket-Protocol: ");
    if (pp != std::string::npos) { pp += 24; connID = req.substr(pp, req.find("\r\n", pp) - pp); }
    std::string r = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n";
    if (!connID.empty()) r += "Sec-WebSocket-Protocol: " + connID + "\r\n";
    r += "\r\n";
    return r;
}

void handleClient(int sock, const std::string& cid) {
    if (!cid.empty()) ws_pool::add(cid, sock);

    while (ws_pool::running) {
        std::string p;
        ws_proto::OpCode op;
        if (!ws_proto::readFrame(sock, p, op)) break;
        if (op == ws_proto::CLOSE) break;
        if (op == ws_proto::PING) {
            std::string pong = ws_proto::createFrame("", ws_proto::PONG);
            ::send(sock, pong.c_str(), (int)pong.size(), 0);
            continue;
        }
        if (op != ws_proto::TEXT) continue;

        ws_pool::updateTime(sock);
        std::string inp = p;
        auto par = ws_json::parse(p);
        if (par.count("text")) inp = par["text"];

        auto ir = aip::engine::inspect(inp);
        if (ir.empty()) continue;
        bool ok = false;
        for (auto& r : ir) if (r.code == "20") { ok = true; break; }

        std::string rt;
        int ml = aip::configure::getInt("max_limit");
        if (ml <= 0) ml = 20000;
        if (!ok) {
            ir = aip::engine::applyMaxLimit(ir, ml);
            rt = aip::engine::marshal(ir);
        } else {
            auto rr = aip::engine::execute(inp);
            rr = aip::engine::applyMaxLimit(rr, ml);
            rt = aip::engine::marshal(rr);
        }

        std::map<std::string, std::string> rm;
        rm["type"] = "exec_result";
        rm["text"] = rt;
        std::string resp = ws_json::obj(rm), fr = ws_proto::createFrame(resp);
        ::send(sock, fr.c_str(), (int)fr.size(), 0);
    }

    ws_pool::remove(sock);
    CLOSE_SOCKET(sock);
}

void heartbeatThread(int sec) {
    while (ws_pool::running) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        auto now = std::chrono::steady_clock::now();
        {
            std::lock_guard<std::mutex> lock(ws_pool::mtx);
            for (auto& [sock, t] : ws_pool::lastComm) {
                auto el = std::chrono::duration_cast<std::chrono::seconds>(now - t).count();
                if (el >= sec) {
                    char tb[64];
                    auto tt = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
                    std::strftime(tb, sizeof(tb), "%Y/%m/%d %H:%M:%S", std::localtime(&tt));
                    std::map<std::string, std::string> h;
                    h["id"] = "heartbeat";
                    h["code"] = "00";
                    h["data"] = tb;
                    std::string fr = ws_proto::createFrame("[" + ws_json::obj(h) + "]");
                    ::send(sock, fr.c_str(), (int)fr.size(), 0);
                    ws_pool::lastComm[sock] = now;
                }
            }
        }
    }
}

} // namespace ws_handler