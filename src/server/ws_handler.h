#pragma once
#include <string>
#include <memory>
#include "sha1.h"
#include "base64.h"
#include "engine/monitor.h"

namespace ws_handler {
    std::string handshake(const std::string& request);
    void handleClient(int sock, const std::string& connID);
    void heartbeatThread(int intervalSeconds);

    // StatusBroadcaster 实现 engine::StatusListener，将指令状态实时推送到全部连接。
    class StatusBroadcaster : public lep::engine::StatusListener {
    public:
        void onStatus(const lep::engine::MonitorEvent& event) override;
    };
}