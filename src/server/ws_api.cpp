#include "ws_api.h"
#include "ws_pool.h"
#include "ws_proto.h"
#include "ws_json.h"
#include "engine/global.h"
#include "engine/marshal.h"
#include "engine/truncate.h"
#include "configure/configure.h"
#include <vector>
#include <sstream>
#include <map>

namespace ws_api {

namespace {

std::string httpResp(const std::string& status, const std::string& body) {
    return "HTTP/1.1 " + status +
           "\r\nContent-Type: application/json; charset=utf-8\r\n"
           "Content-Length: " + std::to_string(body.size()) +
           "\r\n\r\n" + body;
}

} // namespace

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
    return httpResp("200 OK", ws_json::obj(r));
}

std::string send_to(const std::string& rb) {
    auto p = ws_json::parse(rb);

    auto itTarget = p.find("target");
    auto itText = p.find("text");

    std::string t = (itTarget != p.end()) ? itTarget->second : "";
    std::string tx = (itText != p.end()) ? itText->second : "";

    if (t.empty()) {
        std::map<std::string, std::string> r;
        r["code"] = "40";
        r["text"] = "missing target id";
        return httpResp("400 Bad Request", ws_json::obj(r));
    }

    int s = ws_pool::find(t);
    if (s < 0) {
        std::map<std::string, std::string> r;
        r["code"] = "42";
        r["text"] = "target connection not found: " + t;
        return httpResp("404 Not Found", ws_json::obj(r));
    }

    std::map<std::string, std::string> msg;
    msg["type"] = "exec_result";
    msg["text"] = tx;
    std::string frame = ws_proto::createFrame(ws_json::obj(msg));

    if (!ws_pool::sendFrame(s, frame)) {
        std::map<std::string, std::string> r;
        r["code"] = "52";
        r["text"] = "send failed";
        return httpResp("500 Internal Server Error", ws_json::obj(r));
    }

    std::map<std::string, std::string> r;
    r["code"] = "20";
    r["text"] = "sent to " + t;
    return httpResp("200 OK", ws_json::obj(r));
}

std::string execute(const std::string& rb) {
    auto p = ws_json::parse(rb);
    auto it = p.find("content");
    std::string content = (it != p.end()) ? it->second : "";

    if (content.empty()) {
        std::map<std::string, std::string> r;
        r["content"] = "content is empty";
        return httpResp("200 OK", ws_json::obj(r));
    }

    auto ir = lep::engine::inspect(content);
    bool hasValid = false;
    for (auto& x : ir) if (x.code == "20") { hasValid = true; break; }

    int ml = lep::configure::getInt("max_limit");
    if (ml <= 0) ml = 20000;

    std::string resultBytes;
    if (!hasValid) {
        ir = lep::engine::applyMaxLimit(ir, ml);
        resultBytes = lep::engine::marshal(ir);
    } else {
        auto rr = lep::engine::execute(content);
        rr = lep::engine::applyMaxLimit(rr, ml);
        resultBytes = lep::engine::marshal(rr);
    }

    std::map<std::string, std::string> r;
    r["content"] = resultBytes;
    return httpResp("200 OK", ws_json::obj(r));
}

} // namespace ws_api