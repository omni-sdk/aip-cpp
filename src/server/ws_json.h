#pragma once
#include <string>
#include <map>
#include <sstream>

namespace ws_json {
    std::string escape(const std::string& s);
    std::string obj(const std::map<std::string, std::string>& fields);
    std::map<std::string, std::string> parse(const std::string& json);
}