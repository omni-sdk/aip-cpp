#pragma once
#include <string>
#include <map>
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
    extern std::map<int, std::chrono::steady_clock::time_point> lastComm;
    extern std::atomic<bool> running;

    void add(const std::string& id, int sock);
    void remove(int sock);
    void updateTime(int sock);
    std::vector<std::string> list();
    int find(const std::string& id);
}