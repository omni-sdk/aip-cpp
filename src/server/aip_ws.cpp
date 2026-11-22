#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    #define CLOSE_SOCKET closesocket
    using socklen_t = int;
    #undef ERROR
#endif

#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <filesystem>
#include "engine/global.h"
#include "engine/monitor.h"
#include "engine/workspace.h"
#include "configure/configure.h"
#include "logger/logger.h"
#include "ws_handler.h"
#include "ws_api.h"
#include "ws_json.h"
#include "ws_pool.h"

namespace {

// readHttpRequest 读取完整 HTTP 请求（头部 + Content-Length 指定长度）。
// 超时或连接关闭时返回已读取内容。
std::string readHttpRequest(int sock) {
    std::string buf;
    char tmp[8192];

    while (true) {
        int n = static_cast<int>(recv(sock, tmp, sizeof(tmp), 0));
        if (n <= 0) return buf;
        buf.append(tmp, static_cast<size_t>(n));

        // 检查是否已读完全部头部
        size_t headerEnd = buf.find("\r\n\r\n");
        if (headerEnd == std::string::npos) {
            if (buf.size() > 64 * 1024 * 1024) return buf; // 上限保护
            continue;
        }

        // 解析 Content-Length
        size_t clPos = buf.find("Content-Length:");
        if (clPos == std::string::npos) clPos = buf.find("content-length:");
        if (clPos == std::string::npos) return buf;

        size_t lineEnd = buf.find("\r\n", clPos);
        if (lineEnd == std::string::npos) return buf;

        size_t valueStart = clPos + 15;
        while (valueStart < lineEnd && (buf[valueStart] == ' ' || buf[valueStart] == '\t')) ++valueStart;

        long long contentLength = 0;
        try {
            contentLength = std::stoll(buf.substr(valueStart, lineEnd - valueStart));
        } catch (...) {
            return buf;
        }
        if (contentLength < 0) return buf;

        size_t bodyStart = headerEnd + 4;
        size_t bodyHave = buf.size() - bodyStart;
        if (bodyHave >= static_cast<size_t>(contentLength)) return buf;

        // 继续读取剩余 body
        while (bodyHave < static_cast<size_t>(contentLength)) {
            int m = static_cast<int>(recv(sock, tmp, sizeof(tmp), 0));
            if (m <= 0) return buf;
            buf.append(tmp, static_cast<size_t>(m));
            bodyHave += static_cast<size_t>(m);
            if (buf.size() > 64 * 1024 * 1024) return buf;
        }
        return buf;
    }
}

std::string notFoundResponse() {
    std::map<std::string, std::string> r;
    r["code"] = "40";
    r["text"] = "not found";
    std::string b = ws_json::obj(r);
    return "HTTP/1.1 404 Not Found\r\nContent-Type: application/json; charset=utf-8\r\n"
           "Content-Length: " + std::to_string(b.size()) + "\r\n\r\n" + b;
}

void sendAll(int sock, const std::string& data) {
    int sent = 0;
    int total = static_cast<int>(data.size());
    while (sent < total) {
        int n = static_cast<int>(::send(sock, data.c_str() + sent, total - sent, 0));
        if (n <= 0) return;
        sent += n;
    }
}

} // namespace

int main(int argc, char* argv[]) {
    std::string addr = "127.0.0.1";
    int port = 9000;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--addr" && i + 1 < argc) {
            std::string f = argv[++i];
            auto c = f.find(':');
            if (c != std::string::npos) {
                addr = f.substr(0, c);
                try { port = std::stoi(f.substr(c + 1)); } catch (...) { port = 9000; }
            }
        }
    }

    {
        namespace fs = std::filesystem;
        try {
            auto ep = fs::absolute(fs::path(argv[0])).parent_path();
            if (fs::exists(ep / "config" / "app.yaml")) fs::current_path(ep);
        } catch (...) {}
    }

    if (!aip::configure::load("config")) {
        std::cerr << "FATAL: config load failed" << std::endl;
        return 1;
    }
    std::string ws_ = aip::configure::getString("workspace");
    if (ws_.empty()) {
        std::cerr << "FATAL: missing workspace" << std::endl;
        return 1;
    }

    aip::logger::initWithConfig(
        aip::configure::getString("log_dir"),
        aip::configure::getString("log_level"),
        aip::configure::getBool("log_stdout"),
        aip::configure::getBool("log_file")
    );

    // 注册状态广播监听器
    aip::engine::setStatusListener(std::make_shared<ws_handler::StatusBroadcaster>());

#ifdef _WIN32
    WSADATA wd;
    WSAStartup(MAKEWORD(2, 2), &wd);
#endif

    int ss = static_cast<int>(socket(AF_INET, SOCK_STREAM, 0));
    if (ss < 0) {
        std::cerr << "socket failed" << std::endl;
        return 1;
    }

    int opt = 1;
    setsockopt(ss, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<char*>(&opt), sizeof(opt));

    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = inet_addr(addr.c_str());
    sa.sin_port = htons(static_cast<unsigned short>(port));

    if (bind(ss, reinterpret_cast<sockaddr*>(&sa), sizeof(sa)) < 0 ||
        listen(ss, 32) < 0) {
        std::cerr << "bind/listen failed on " << addr << ":" << port << std::endl;
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    std::cout << "AIP WebSocket Server running on ws://" << addr << ":" << port << "/ws" << std::endl;
    std::cout << "API endpoints: http://" << addr << ":" << port << "/api/list, "
              << "/api/send, /api/execute" << std::endl;

    // 心跳：配置 <= 0 时关闭
    int hi = aip::configure::getInt("heartbeat");
    if (hi > 0) {
        std::thread(ws_handler::heartbeatThread, hi).detach();
        std::cout << "Heartbeat enabled: " << hi << "s" << std::endl;
    } else {
        std::cout << "Heartbeat disabled" << std::endl;
    }

    while (ws_pool::running) {
        sockaddr_in ca{};
        socklen_t cl = sizeof(ca);
        int cs = static_cast<int>(accept(ss, reinterpret_cast<sockaddr*>(&ca), &cl));
        if (cs < 0) continue;

        std::thread([cs]() {
            std::string req = readHttpRequest(cs);
            if (req.empty()) {
                CLOSE_SOCKET(cs);
                return;
            }

            // WebSocket 升级
            if (req.find("Upgrade: websocket") != std::string::npos ||
                req.find("Upgrade: WebSocket") != std::string::npos) {
                std::string cid;
                auto pp = req.find("Sec-WebSocket-Protocol: ");
                if (pp != std::string::npos) {
                    pp += 24;
                    auto pe = req.find("\r\n", pp);
                    cid = req.substr(pp, pe - pp);
                }
                std::string resp = ws_handler::handshake(req);
                if (resp.empty()) {
                    CLOSE_SOCKET(cs);
                    return;
                }
                sendAll(cs, resp);
                std::thread(ws_handler::handleClient, cs, cid).detach();
                return;
            }

            // HTTP 接口
            size_t bodyPos = req.find("\r\n\r\n");
            std::string body = (bodyPos == std::string::npos) ? "" : req.substr(bodyPos + 4);

            std::string resp;
            if (req.rfind("GET /api/list", 0) == 0) {
                resp = ws_api::list();
            } else if (req.rfind("POST /api/send", 0) == 0) {
                resp = ws_api::send_to(body);
            } else if (req.rfind("POST /api/execute", 0) == 0) {
                resp = ws_api::execute(body);
            } else {
                resp = notFoundResponse();
            }

            sendAll(cs, resp);
            CLOSE_SOCKET(cs);
        }).detach();
    }

    CLOSE_SOCKET(ss);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}