#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    #define CLOSE_SOCKET closesocket
    using socklen_t = int;
    // 解决 Windows.h 的 ERROR 宏冲突
    #undef ERROR
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #define CLOSE_SOCKET close
#endif

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <ctime>
#include <algorithm>

#include "engine/global.h"
#include "engine/marshal.h"
#include "engine/truncate.h"
#include "configure/configure.h"
#include "logger/logger.h"

using namespace aip;

namespace json {

std::string escape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out += c;
    }
    return out;
}

std::string obj(const std::map<std::string, std::string>& fields) {
    std::ostringstream oss;
    oss << "{";
    bool first = true;
    for (auto& [k, v] : fields) {
        if (!first) oss << ",";
        oss << "\"" << k << "\":\"" << escape(v) << "\"";
        first = false;
    }
    oss << "}";
    return oss.str();
}

std::string arr(const std::vector<std::map<std::string, std::string>>& items) {
    std::ostringstream oss;
    oss << "[";
    for (size_t i = 0; i < items.size(); i++) {
        if (i > 0) oss << ",";
        oss << obj(items[i]);
    }
    oss << "]";
    return oss.str();
}

std::map<std::string, std::string> parse(const std::string& json) {
    std::map<std::string, std::string> result;
    size_t pos = 0;
    while (pos < json.size()) {
        auto keyStart = json.find('"', pos);
        if (keyStart == std::string::npos) break;
        auto keyEnd = json.find('"', keyStart + 1);
        if (keyEnd == std::string::npos) break;
        std::string key = json.substr(keyStart + 1, keyEnd - keyStart - 1);
        pos = keyEnd + 1;
        auto colon = json.find(':', pos);
        if (colon == std::string::npos) break;
        auto valStart = json.find('"', colon + 1);
        if (valStart == std::string::npos) break;
        auto valEnd = json.find('"', valStart + 1);
        if (valEnd == std::string::npos) break;
        std::string value = json.substr(valStart + 1, valEnd - valStart - 1);
        result[key] = value;
        pos = valEnd + 1;
    }
    return result;
}

} // namespace json

namespace ws {

enum OpCode {
    TEXT = 1,
    CLOSE = 8,
    PING = 9,
    PONG = 10
};

std::string createFrame(const std::string& payload, OpCode opcode = TEXT) {
    std::string frame;
    frame += (char)(0x80 | opcode);
    size_t len = payload.size();
    if (len <= 125) {
        frame += (char)len;
    } else if (len <= 65535) {
        frame += (char)126;
        frame += (char)((len >> 8) & 0xFF);
        frame += (char)(len & 0xFF);
    } else {
        frame += (char)127;
        for (int i = 7; i >= 0; i--) frame += (char)((len >> (i * 8)) & 0xFF);
    }
    frame += payload;
    return frame;
}

bool readFrame(int socket, std::string& payload, OpCode& opcode) {
    unsigned char header[2];
    int n = recv(socket, (char*)header, 2, 0);
    if (n != 2) return false;
    opcode = (OpCode)(header[0] & 0x0F);
    bool masked = (header[1] & 0x80) != 0;
    size_t len = header[1] & 0x7F;
    if (len == 126) {
        unsigned char ext[2];
        if (recv(socket, (char*)ext, 2, 0) != 2) return false;
        len = (ext[0] << 8) | ext[1];
    } else if (len == 127) {
        unsigned char ext[8];
        if (recv(socket, (char*)ext, 8, 0) != 8) return false;
        len = 0;
        for (int i = 0; i < 8; i++) len = (len << 8) | ext[i];
    }
    char mask[4] = {0};
    if (masked) {
        if (recv(socket, mask, 4, 0) != 4) return false;
    }
    payload.resize(len);
    size_t received = 0;
    while (received < len) {
        n = recv(socket, &payload[received], (int)(len - received), 0);
        if (n <= 0) return false;
        received += n;
    }
    if (masked) {
        for (size_t i = 0; i < len; i++) payload[i] ^= mask[i % 4];
    }
    return true;
}

} // namespace ws

static std::mutex poolMutex;
static std::map<std::string, int> connPool;
static std::map<int, std::string> socketIds;
static std::map<int, std::chrono::steady_clock::time_point> lastCommTimes;
static std::atomic<bool> running{true};

std::string marshalResults(const std::vector<engine::Result>& results) {
    std::string format = configure::getString("output_format");
    std::string output = engine::marshal(results);
    if (format == "json") {
        std::vector<std::map<std::string, std::string>> items;
        for (auto& r : results) {
            std::map<std::string, std::string> m;
            m["id"] = r.id;
            m["code"] = r.code;
            m["text"] = r.text;
            if (r.data.has_value() && r.data.type() == typeid(std::string))
                m["data"] = std::any_cast<std::string>(r.data);
            if (r.truncated) {
                m["truncated"] = "true";
                if (r.read_bytes) m["read"] = std::to_string(*r.read_bytes);
                if (r.total_bytes) m["total"] = std::to_string(*r.total_bytes);
            }
            items.push_back(m);
        }
        return json::arr(items);
    }
    return output;
}

void handleClient(int clientSocket, const std::string& connID) {
    if (!connID.empty()) {
        std::lock_guard<std::mutex> lock(poolMutex);
        connPool[connID] = clientSocket;
        socketIds[clientSocket] = connID;
        lastCommTimes[clientSocket] = std::chrono::steady_clock::now();
    }

    while (running) {
        std::string payload;
        ws::OpCode opcode;
        if (!ws::readFrame(clientSocket, payload, opcode)) break;
        
        if (opcode == ws::CLOSE) break;
        if (opcode == ws::PING) {
            std::string pong = ws::createFrame("", ws::PONG);
            send(clientSocket, pong.c_str(), (int)pong.size(), 0);
            continue;
        }
        if (opcode != ws::TEXT) continue;

        {
            std::lock_guard<std::mutex> lock(poolMutex);
            lastCommTimes[clientSocket] = std::chrono::steady_clock::now();
        }

        std::string aipInput = payload;
        auto parsed = json::parse(payload);
        if (parsed.count("text")) aipInput = parsed["text"];

        auto inspectResults = engine::inspect(aipInput);
        if (inspectResults.empty()) continue;
        bool hasValid = false;
        for (auto& r : inspectResults) {
            if (r.code == "20") { hasValid = true; break; }
        }

        std::string resultText;
        if (!hasValid) {
            int maxLimit = configure::getInt("max_limit");
            if (maxLimit <= 0) maxLimit = 20000;
            inspectResults = engine::applyMaxLimit(inspectResults, maxLimit);
            resultText = marshalResults(inspectResults);
        } else {
            auto results = engine::execute(aipInput);
            int maxLimit = configure::getInt("max_limit");
            if (maxLimit <= 0) maxLimit = 20000;
            results = engine::applyMaxLimit(results, maxLimit);
            resultText = marshalResults(results);
        }

        std::map<std::string, std::string> respMap;
        respMap["type"] = "exec_result";
        respMap["text"] = resultText;
        std::string response = json::obj(respMap);
        std::string frame = ws::createFrame(response);
        send(clientSocket, frame.c_str(), (int)frame.size(), 0);
    }

    {
        std::lock_guard<std::mutex> lock(poolMutex);
        auto it = socketIds.find(clientSocket);
        if (it != socketIds.end()) {
            connPool.erase(it->second);
            socketIds.erase(clientSocket);
        }
        lastCommTimes.erase(clientSocket);
    }
    CLOSE_SOCKET(clientSocket);
}

std::string wsHandshake(const std::string& request) {
    auto keyPos = request.find("Sec-WebSocket-Key: ");
    if (keyPos == std::string::npos) return "";
    keyPos += 19;
    auto keyEnd = request.find("\r\n", keyPos);
    std::string key = request.substr(keyPos, keyEnd - keyPos);
    std::string acceptKey = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    return "HTTP/1.1 101 Switching Protocols\r\n"
           "Upgrade: websocket\r\n"
           "Connection: Upgrade\r\n"
           "Sec-WebSocket-Accept: " + acceptKey + "\r\n\r\n";
}

void heartbeatThread(int intervalSeconds) {
    while (running) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        auto now = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock(poolMutex);
        for (auto& [socket, lastTime] : lastCommTimes) {
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - lastTime).count();
            if (elapsed >= intervalSeconds) {
                std::map<std::string, std::string> hb;
                hb["id"] = "heartbeat";
                hb["code"] = "00";
                auto t = std::chrono::system_clock::now();
                auto tt = std::chrono::system_clock::to_time_t(t);
                char timeBuf[64];
                std::strftime(timeBuf, sizeof(timeBuf), "%Y/%m/%d %H:%M:%S", std::localtime(&tt));
                hb["data"] = timeBuf;
                std::string hbJson = json::obj(hb);
                std::string frame = ws::createFrame("[" + hbJson + "]");
                send(socket, frame.c_str(), (int)frame.size(), 0);
                lastCommTimes[socket] = now;
            }
        }
    }
}

std::string handleAPIList() {
    std::vector<std::string> ids;
    {
        std::lock_guard<std::mutex> lock(poolMutex);
        for (auto& [id, _] : connPool) ids.push_back(id);
    }
    std::ostringstream data;
    data << "[";
    for (size_t i = 0; i < ids.size(); i++) {
        if (i > 0) data << ",";
        data << "\"" << ids[i] << "\"";
    }
    data << "]";
    std::map<std::string, std::string> resp;
    resp["code"] = "20";
    resp["text"] = "success";
    resp["data"] = data.str();
    resp["count"] = std::to_string(ids.size());
    std::string body = json::obj(resp);
    return "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
}

std::string handleAPISend(const std::string& requestBody) {
    auto parsed = json::parse(requestBody);
    std::string target = parsed["target"];
    std::string text = parsed["text"];
    if (target.empty()) {
        std::string body = json::obj({{"code","40"},{"text","missing target id"}});
        return "HTTP/1.1 400 Bad Request\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    }
    int sock = -1;
    {
        std::lock_guard<std::mutex> lock(poolMutex);
        auto it = connPool.find(target);
        if (it == connPool.end()) {
            std::string body = json::obj({{"code","42"},{"text","target not found: " + target}});
            return "HTTP/1.1 404 Not Found\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
        }
        sock = it->second;
    }
    std::string frame = ws::createFrame(text);
    send(sock, frame.c_str(), (int)frame.size(), 0);
    std::string body = json::obj({{"code","20"},{"text","sent to " + target}});
    return "HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
}

void handleHTTP(int clientSocket) {
    char buffer[8192] = {0};
    int n = recv(clientSocket, buffer, sizeof(buffer) - 1, 0);
    if (n <= 0) { CLOSE_SOCKET(clientSocket); return; }
    std::string request(buffer, n);
    
    if (request.find("Upgrade: websocket") != std::string::npos) {
        std::string connID;
        auto protoPos = request.find("Sec-WebSocket-Protocol: ");
        if (protoPos != std::string::npos) {
            protoPos += 24;
            auto protoEnd = request.find("\r\n", protoPos);
            connID = request.substr(protoPos, protoEnd - protoPos);
        }
        std::string response = wsHandshake(request);
        if (!connID.empty()) {
            response = "HTTP/1.1 101 Switching Protocols\r\n"
                       "Upgrade: websocket\r\n"
                       "Connection: Upgrade\r\n"
                       "Sec-WebSocket-Accept: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                       "Sec-WebSocket-Protocol: " + connID + "\r\n\r\n";
        }
        send(clientSocket, response.c_str(), (int)response.size(), 0);
        std::thread(handleClient, clientSocket, connID).detach();
        return;
    }
    
    std::string response;
    if (request.find("GET /api/list") == 0) {
        response = handleAPIList();
    } else if (request.find("POST /api/send") == 0) {
        auto bodyPos = request.find("\r\n\r\n");
        std::string body = (bodyPos != std::string::npos) ? request.substr(bodyPos + 4) : "";
        response = handleAPISend(body);
    } else {
        std::string body = json::obj({{"code","40"},{"text","not found"}});
        response = "HTTP/1.1 404 Not Found\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
    }
    send(clientSocket, response.c_str(), (int)response.size(), 0);
    CLOSE_SOCKET(clientSocket);
}

int main(int argc, char* argv[]) {
    std::string addr = "127.0.0.1";
    int port = 9000;
    
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--addr" && i + 1 < argc) {
            std::string full = argv[++i];
            auto colon = full.find(':');
            if (colon != std::string::npos) {
                addr = full.substr(0, colon);
                port = std::stoi(full.substr(colon + 1));
            }
        }
    }

#ifdef _WIN32
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
#endif

    configure::load("config");
    bool logStdout = configure::getBool("log_stdout");
    bool logFile = configure::getBool("log_file");
    std::string logDir = configure::getString("log_dir");
    if (logDir.empty()) logDir = "./logs";
    std::string logLevel = configure::getString("log_level");
    if (logLevel.empty()) logLevel = "info";
    logger::initWithConfig(logDir, logLevel, logStdout, logFile);

    int serverSocket = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket < 0) {
        logger::Error("Failed to create socket");
        return 1;
    }

    int opt = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = inet_addr(addr.c_str());
    serverAddr.sin_port = htons(port);

    if (bind(serverSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        logger::Error("Failed to bind to %s:%d", addr.c_str(), port);
        return 1;
    }

    if (listen(serverSocket, 10) < 0) {
        logger::Error("Failed to listen");
        return 1;
    }

    logger::Info("AIP WebSocket server starting on ws://%s:%d/ws", addr.c_str(), port);
    logger::Info("API endpoints: http://%s:%d/api/list, http://%s:%d/api/send", addr.c_str(), port, addr.c_str(), port);

    int heartbeatInterval = configure::getInt("heartbeat");
    if (heartbeatInterval <= 0) heartbeatInterval = 30;
    std::thread heartbeat(heartbeatThread, heartbeatInterval);
    heartbeat.detach();

    while (running) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        int clientSocket = (int)accept(serverSocket, (sockaddr*)&clientAddr, &clientLen);
        if (clientSocket < 0) continue;
        std::thread(handleHTTP, clientSocket).detach();
    }

    CLOSE_SOCKET(serverSocket);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}