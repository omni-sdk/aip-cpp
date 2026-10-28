#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    #define CLOSE_SOCKET closesocket
    using socklen_t = int;
    #undef ERROR
#endif

#include <iostream>
#include <string>
#include <thread>
#include <filesystem>
#include "engine/global.h"
#include "engine/workspace.h"
#include "configure/configure.h"
#include "logger/logger.h"
#include "ws_handler.h"
#include "ws_api.h"
#include "ws_json.h"
#include "ws_pool.h"

int main(int argc, char* argv[]) {
    std::string addr = "127.0.0.1";
    int port = 9000;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--addr" && i + 1 < argc) {
            std::string f = argv[++i];
            auto c = f.find(':');
            if (c != std::string::npos) { addr = f.substr(0, c); port = std::stoi(f.substr(c + 1)); }
        }
    }

    { namespace fs = std::filesystem;
      try { auto ep = fs::absolute(fs::path(argv[0])).parent_path(); if (fs::exists(ep / "config" / "app.yaml")) fs::current_path(ep); } catch (...) {} }

    if (!aip::configure::load("config")) { std::cerr << "FATAL: config load failed" << std::endl; return 1; }
    std::string ws_ = aip::configure::getString("workspace");
    if (ws_.empty()) { std::cerr << "FATAL: missing workspace" << std::endl; return 1; }
    aip::engine::setWorkspaceRoot(ws_);
    aip::logger::initWithConfig(
        aip::configure::getString("log_dir"),
        aip::configure::getString("log_level"),
        aip::configure::getBool("log_stdout"),
        aip::configure::getBool("log_file")
    );

#ifdef _WIN32
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
#endif
    int ss = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (ss < 0) { std::cerr << "socket failed" << std::endl; return 1; }
    int opt = 1; setsockopt(ss, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));
    sockaddr_in sa{}; sa.sin_family = AF_INET; sa.sin_addr.s_addr = inet_addr(addr.c_str()); sa.sin_port = htons(port);
    if (bind(ss, (sockaddr*)&sa, sizeof(sa)) < 0 || listen(ss, 10) < 0) { std::cerr << "bind/listen failed" << std::endl; return 1; }

    std::cout << "AIP WebSocket Server running on ws://" << addr << ":" << port << "/ws" << std::endl;
    int hi = aip::configure::getInt("heartbeat"); if (hi <= 0) hi = 30;
    std::thread(ws_handler::heartbeatThread, hi).detach();

    while (ws_pool::running) {
        sockaddr_in ca{}; socklen_t cl = sizeof(ca);
        int cs = (int)accept(ss, (sockaddr*)&ca, &cl);
        if (cs < 0) continue;
        std::thread([](int s) {
            char buf[8192] = {0};
            int n = recv(s, buf, sizeof(buf) - 1, 0);
            if (n <= 0) { CLOSE_SOCKET(s); return; }
            std::string req(buf, n);
            if (req.find("Upgrade: websocket") != std::string::npos) {
                std::string cid;
                auto pp = req.find("Sec-WebSocket-Protocol: ");
                if (pp != std::string::npos) { pp += 24; cid = req.substr(pp, req.find("\r\n", pp) - pp); }
                std::string resp = ws_handler::handshake(req);
                ::send(s, resp.c_str(), (int)resp.size(), 0);
                std::thread(ws_handler::handleClient, s, cid).detach();
                return;
            }
            std::string resp;
            if (req.find("GET /api/list") == 0) resp = ws_api::list();
            else if (req.find("POST /api/send") == 0) { auto bp = req.find("\r\n\r\n"); resp = ws_api::send_to(bp != std::string::npos ? req.substr(bp + 4) : ""); }
            else { std::map<std::string, std::string> r; r["code"] = "40"; r["text"] = "not found"; std::string b = ws_json::obj(r); resp = "HTTP/1.1 404 Not Found\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(b.size()) + "\r\n\r\n" + b; }
            ::send(s, resp.c_str(), (int)resp.size(), 0);
            CLOSE_SOCKET(s);
        }, cs).detach();
    }

    CLOSE_SOCKET(ss);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}