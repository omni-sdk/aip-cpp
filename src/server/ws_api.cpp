#include "ws_api.h"
#include "ws_pool.h"
#include "ws_proto.h"
#include "ws_json.h"
#include <vector>
#include <sstream>
#include <map>

#ifdef _WIN32
    #include <winsock2.h>
#else
    #include <sys/socket.h>
#endif

namespace ws_api {

std::string list() {
    auto ids = ws_pool::list();
    std::ostringstream d;
    d << "[";
    for (size_t i = 0; i < ids.size(); i++) {
        if (i) d << ",";
        d << "\"" << ids[i] << "\"";
    }
    d << "]";
    std::map<std::string, std::string> r;
    r["code"] = "20";
    r["text"] = "success";
    r["data"] = d.str();
    r["count"] = std::to_string(ids.size());
    std::string b = ws_json::obj(r);
    return "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(b.size()) + "\r\n\r\n" + b;
}

std::string send_to(const std::string& rb) {
    auto p = ws_json::parse(rb);
    std::string t = p["target"], tx = p["text"];
    if (t.empty()) {
        std::map<std::string, std::string> r;
        r["code"] = "40"; r["text"] = "missing target id";
        std::string b = ws_json::obj(r);
        return "HTTP/1.1 400 Bad Request\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(b.size()) + "\r\n\r\n" + b;
    }
    int s = ws_pool::find(t);
    if (s < 0) {
        std::map<std::string, std::string> r;
        r["code"] = "42"; r["text"] = "target not found: " + t;
        std::string b = ws_json::obj(r);
        return "HTTP/1.1 404 Not Found\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(b.size()) + "\r\n\r\n" + b;
    }
    std::string fr = ws_proto::createFrame(tx);
    ::send(s, fr.c_str(), (int)fr.size(), 0);
    std::map<std::string, std::string> r;
    r["code"] = "20"; r["text"] = "sent to " + t;
    std::string b = ws_json::obj(r);
    return "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(b.size()) + "\r\n\r\n" + b;
}

} // namespace ws_api