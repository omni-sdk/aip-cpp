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

namespace {

std::string extractText(const std::string& payload) {
    auto par = ws_json::parse(payload);
    auto it = par.find("text");
    if (it != par.end() && !it->second.empty()) return it->second;
    return payload;
}

} // namespace

void StatusBroadcaster::onStatus(const aip::engine::MonitorEvent& event) {
    std::map<std::string, std::string> m;
    m["type"] = "status";
    m["id"] = event.id;
    m["status"] = event.state;
    if (!event.text.empty()) m["text"] = event.text;

    std::string frame = ws_proto::createFrame(ws_json::obj(m));
    for (int s : ws_pool::allSockets()) {
        ws_pool::sendFrame(s, frame);
    }
}

std::string handshake(const std::string& req) {
    auto kp = req.find("Sec-WebSocket-Key: ");
    if (kp == std::string::npos) return "";
    kp += 19;
    auto ke = req.find("\r\n", kp);
    if (ke == std::string::npos) return "";
    std::string key = req.substr(kp, ke - kp);
    while (!key.empty() && (key.back() == ' ' || key.back() == '\r')) key.pop_back();

    std::string magic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    std::string sha1Hex = sha1::hash(key + magic);
    std::string sha1Bin;
    for (size_t i = 0; i + 1 < sha1Hex.length(); i += 2)
        sha1Bin += (char)strtol(sha1Hex.substr(i, 2).c_str(), nullptr, 16);
    std::string accept = base64::encode(sha1Bin);

    std::string connID;
    auto pp = req.find("Sec-WebSocket-Protocol: ");
    if (pp != std::string::npos) {
        pp += 24;
        auto pe = req.find("\r\n", pp);
        if (pe != std::string::npos) connID = req.substr(pp, pe - pp);
    }

    std::string r = "HTTP/1.1 101 Switching Protocols\r\n"
                    "Upgrade: websocket\r\n"
                    "Connection: Upgrade\r\n"
                    "Sec-WebSocket-Accept: " + accept + "\r\n";
    if (!connID.empty()) r += "Sec-WebSocket-Protocol: " + connID + "\r\n";
    r += "\r\n";
    return r;
}

void handleClient(int sock, const std::string& cid) {
    if (!cid.empty()) {
        ws_pool::add(cid, sock);
    } else {
        ws_pool::registerSock(sock);
    }

    while (ws_pool::running) {
        std::string p;
        ws_proto::OpCode op;
        if (!ws_proto::readFrame(sock, p, op)) break;
        if (op == ws_proto::CLOSE) break;
        if (op == ws_proto::PING) {
            std::string pong = ws_proto::createFrame("", ws_proto::PONG);
            if (!ws_pool::sendFrame(sock, pong)) break;
            continue;
        }
        if (op != ws_proto::TEXT) continue;

        ws_pool::updateTime(sock);

        std::string inp = extractText(p);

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
        std::string resp = ws_json::obj(rm);
        if (!ws_pool::sendFrame(sock, ws_proto::createFrame(resp))) break;
    }

    ws_pool::remove(sock);
    ws_pool::closeSock(sock);
}

void heartbeatThread(int sec) {
    if (sec <= 0) return;

    while (ws_pool::running) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        auto now = std::chrono::steady_clock::now();

        std::vector<int> socks = ws_pool::allSockets();

        for (int sock : socks) {
            bool due = false;
            {
                std::lock_guard<std::mutex> lock(ws_pool::mtx);
                auto it = ws_pool::lastComm.find(sock);
                if (it == ws_pool::lastComm.end()) continue;
                auto el = std::chrono::duration_cast<std::chrono::seconds>(now - it->second).count();
                due = (el >= sec);
            }
            if (!due) continue;

            char tb[64];
            auto tt = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
            std::tm tmv{};
#ifdef _WIN32
            localtime_s(&tmv, &tt);
#else
            localtime_r(&tt, &tmv);
#endif
            std::snprintf(tb, sizeof(tb), "%d/%d/%d %02d:%02d:%02d",
                          tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                          tmv.tm_hour, tmv.tm_min, tmv.tm_sec);

            std::string heartbeat = "id:heartbeat\ncode:00\ndata:" + std::string(tb);

            std::map<std::string, std::string> h;
            h["type"] = "exec_result";
            h["text"] = heartbeat;
            if (ws_pool::sendFrame(sock, ws_proto::createFrame(ws_json::obj(h)))) {
                ws_pool::updateTime(sock);
            }
        }
    }
}

} // namespace ws_handler