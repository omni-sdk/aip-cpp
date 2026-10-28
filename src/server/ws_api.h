#pragma once
#include <string>

namespace ws_api {
    std::string list();
    std::string send_to(const std::string& requestBody);
}