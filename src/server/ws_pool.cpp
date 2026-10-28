#include "ws_pool.h"

namespace ws_pool {
    std::mutex mtx;
    std::map<std::string, int> connPool;
    std::map<int, std::string> socketIds;
    std::map<int, std::chrono::steady_clock::time_point> lastComm;
    std::atomic<bool> running{true};

    void add(const std::string& id, int sock) {
        std::lock_guard<std::mutex> lock(mtx);
        connPool[id] = sock;
        socketIds[sock] = id;
        lastComm[sock] = std::chrono::steady_clock::now();
    }

    void remove(int sock) {
        std::lock_guard<std::mutex> lock(mtx);
        auto it = socketIds.find(sock);
        if (it != socketIds.end()) {
            connPool.erase(it->second);
            socketIds.erase(sock);
        }
        lastComm.erase(sock);
    }

    void updateTime(int sock) {
        std::lock_guard<std::mutex> lock(mtx);
        lastComm[sock] = std::chrono::steady_clock::now();
    }

    std::vector<std::string> list() {
        std::lock_guard<std::mutex> lock(mtx);
        std::vector<std::string> ids;
        for (auto& [id, _] : connPool) ids.push_back(id);
        return ids;
    }

    int find(const std::string& id) {
        std::lock_guard<std::mutex> lock(mtx);
        auto it = connPool.find(id);
        return (it != connPool.end()) ? it->second : -1;
    }
}