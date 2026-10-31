#include "ws_pool.h"

namespace ws_pool {
    std::mutex mtx;
    std::map<std::string, int> connPool;
    std::map<int, std::string> socketIds;
    std::set<int> allConns;
    std::map<int, std::chrono::steady_clock::time_point> lastComm;
    std::atomic<bool> running{true};

    namespace {
        std::mutex writeMtx;
        std::map<int, std::mutex*> writeLocks;

        std::mutex* lockOf(int sock) {
            auto it = writeLocks.find(sock);
            if (it != writeLocks.end()) return it->second;
            auto* m = new std::mutex();
            writeLocks[sock] = m;
            return m;
        }
    }

    void add(const std::string& id, int sock) {
        std::lock_guard<std::mutex> lock(mtx);
        connPool[id] = sock;
        socketIds[sock] = id;
        allConns.insert(sock);
        lastComm[sock] = std::chrono::steady_clock::now();
    }

    void remove(int sock) {
        std::lock_guard<std::mutex> lock(mtx);
        auto it = socketIds.find(sock);
        if (it != socketIds.end()) {
            connPool.erase(it->second);
            socketIds.erase(sock);
        }
        allConns.erase(sock);
        lastComm.erase(sock);
    }

    void registerSock(int sock) {
        std::lock_guard<std::mutex> lock(mtx);
        allConns.insert(sock);
        lastComm[sock] = std::chrono::steady_clock::now();
    }

    void unregisterSock(int sock) {
        std::lock_guard<std::mutex> lock(mtx);
        allConns.erase(sock);
        lastComm.erase(sock);
    }

    void updateTime(int sock) {
        std::lock_guard<std::mutex> lock(mtx);
        lastComm[sock] = std::chrono::steady_clock::now();
    }

    std::vector<std::string> list() {
        std::lock_guard<std::mutex> lock(mtx);
        std::vector<std::string> ids;
        for (auto& kv : connPool) ids.push_back(kv.first);
        return ids;
    }

    std::vector<int> allSockets() {
        std::lock_guard<std::mutex> lock(mtx);
        std::vector<int> socks;
        for (int s : allConns) socks.push_back(s);
        return socks;
    }

    int find(const std::string& id) {
        std::lock_guard<std::mutex> lock(mtx);
        auto it = connPool.find(id);
        return (it != connPool.end()) ? it->second : -1;
    }

    bool sendFrame(int sock, const std::string& frame) {
        if (sock < 0) return false;

        std::mutex* m = nullptr;
        {
            std::lock_guard<std::mutex> lock(writeMtx);
            m = lockOf(sock);
        }

        std::lock_guard<std::mutex> wlock(*m);
        int sent = 0;
        int total = static_cast<int>(frame.size());
        while (sent < total) {
            int n = static_cast<int>(::send(sock, frame.c_str() + sent, total - sent, 0));
            if (n <= 0) return false;
            sent += n;
        }
        return true;
    }

    void closeSock(int sock) {
        {
            std::lock_guard<std::mutex> lock(writeMtx);
            auto it = writeLocks.find(sock);
            if (it != writeLocks.end()) {
                delete it->second;
                writeLocks.erase(it);
            }
        }
        CLOSE_SOCKET(sock);
    }
}