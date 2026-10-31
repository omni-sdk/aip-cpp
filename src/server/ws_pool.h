#pragma once
#include <string>
#include <map>
#include <set>
#include <mutex>
#include <chrono>
#include <atomic>
#include <vector>

#ifdef _WIN32
    #include <winsock2.h>
    #define CLOSE_SOCKET closesocket
#else
    #include <unistd.h>
    #define CLOSE_SOCKET close
#endif

namespace ws_pool {
    extern std::mutex mtx;
    extern std::map<std::string, int> connPool;
    extern std::map<int, std::string> socketIds;
    extern std::set<int> allConns;
    extern std::map<int, std::chrono::steady_clock::time_point> lastComm;
    extern std::atomic<bool> running;

    void add(const std::string& id, int sock);
    void remove(int sock);
    void registerSock(int sock);
    void unregisterSock(int sock);
    void updateTime(int sock);
    std::vector<std::string> list();
    std::vector<int> allSockets();
    int find(const std::string& id);

    // sendFrame 线程安全地发送一帧到指定 socket。
    // 内部对每个 socket 加写锁，避免 status 广播与 /api/send 并发写导致帧交错。
    bool sendFrame(int sock, const std::string& frame);

    // closeSock 关闭 socket 并移除其写锁。
    void closeSock(int sock);
}