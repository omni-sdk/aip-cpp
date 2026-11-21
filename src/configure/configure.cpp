#include "configure/configure.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>

namespace lep {
namespace configure {

static std::map<std::string, std::any> store;
static std::mutex mtx;
static bool loaded = false;

// 简单的 YAML 解析器（支持顶级键值对）
static void parseSimpleYAML(const std::string& path, std::map<std::string, std::any>& out) {
    std::ifstream f(path);
    if (!f) return;
    std::string line;
    while (std::getline(f, line)) {
        // 跳过注释和空行
        size_t nonSpace = line.find_first_not_of(" \t\r\n");
        if (nonSpace == std::string::npos || line[nonSpace] == '#') continue;
        auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = line.substr(0, colon);
        std::string value = line.substr(colon + 1);
        // trim
        key.erase(0, key.find_first_not_of(" \t"));
        key.erase(key.find_last_not_of(" \t\r\n") + 1);
        value.erase(0, value.find_first_not_of(" \t"));
        value.erase(value.find_last_not_of(" \t\r\n") + 1);
        if (!key.empty()) out[key] = value;
    }
}

bool load(const std::string& configDir) {
    std::lock_guard<std::mutex> lock(mtx);
    namespace fs = std::filesystem;
    store.clear();
    if (!fs::exists(configDir)) {
        store["workspace"] = std::string("./");
        store["mode"] = std::string("single");
        store["on_error"] = std::string("stop");
        store["log_level"] = std::string("info");
        store["log_dir"] = std::string("./logs");
        store["max_limit"] = std::string("20000");
        store["output_format"] = std::string("lep");
        loaded = true;
        return true;
    }
    for (const auto& entry : fs::directory_iterator(configDir)) {
        if (entry.is_directory()) continue;
        std::string ext = entry.path().extension().string();
        if (ext != ".yaml" && ext != ".yml" && ext != ".json") continue;
        parseSimpleYAML(entry.path().string(), store);
    }
    loaded = true;
    return true;
}

bool isLoaded() { return loaded; }

std::string getString(const std::string& key) {
    std::lock_guard<std::mutex> lock(mtx);
    auto it = store.find(key);
    if (it == store.end()) return "";
    try { return std::any_cast<std::string>(it->second); } catch (...) { return ""; }
}

int getInt(const std::string& key) {
    auto s = getString(key);
    if (s.empty()) return 0;
    try { return std::stoi(s); } catch (...) { return 0; }
}

bool getBool(const std::string& key) {
    auto s = getString(key);
    return s == "true" || s == "1";
}

void set(const std::string& key, const std::any& value) {
    std::lock_guard<std::mutex> lock(mtx);
    store[key] = value;
}

std::map<std::string, std::any> exportAll() {
    std::lock_guard<std::mutex> lock(mtx);
    return store;
}

} // namespace configure
} // namespace lep