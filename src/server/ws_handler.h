#pragma once
#include <string>
#include "sha1.h"
#include "base64.h"

namespace ws_handler {
    std::string handshake(const std::string& request);
    void handleClient(int sock, const std::string& connID);
    void heartbeatThread(int intervalSeconds);
}