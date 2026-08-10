#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <filesystem>
#include "engine/global.h"
#include "engine/marshal.h"
#include "engine/truncate.h"
#include "configure/configure.h"
#include "logger/logger.h"

int main(int argc, char* argv[]) {
    std::string input;
    std::string configPath = "config/app.yaml";

    // 简单参数解析
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--text" && i + 1 < argc) {
            input = argv[++i];
        } else if (arg == "--config" && i + 1 < argc) {
            configPath = argv[++i];
        }
    }

    if (input.empty()) {
        // 尝试从标准输入读取
        std::string line;
        if (std::getline(std::cin, line) && !line.empty()) {
            input = line;
        }
    }

    if (input.empty()) {
        return 0;
    }

    // 切换到可执行文件所在目录
    namespace fs = std::filesystem;
    try {
        fs::path exePath = fs::absolute(fs::path(argv[0])).parent_path();
        fs::path confFile = exePath / configPath;
        if (fs::exists(confFile)) {
            fs::current_path(exePath);
        }
    } catch (...) {}

    // 加载配置
    if (!aip::configure::load("config")) {
        // 设置默认值
        aip::configure::set("workspace", std::string("./"));
        aip::configure::set("mode", std::string("multi"));
        aip::configure::set("on_error", std::string("continue"));
        aip::configure::set("max_limit", 20000);
        aip::configure::set("output_format", std::string("aip"));
    }

    // 预检指令
    auto inspectResults = aip::engine::inspect(input);
    if (inspectResults.empty()) return 0;
    bool hasValid = false;
    for (auto& r : inspectResults) {
        if (r.code == "20") { hasValid = true; break; }
    }
    if (!hasValid) return 0;

    // 初始化日志
    bool logStdout = aip::configure::getBool("log_stdout");
    bool logFile = aip::configure::getBool("log_file");
    std::string logDir = aip::configure::getString("log_dir");
    if (logDir.empty()) logDir = "./logs";
    std::string logLevel = aip::configure::getString("log_level");
    if (logLevel.empty()) logLevel = "info";
    try {
        aip::logger::initWithConfig(logDir, logLevel, logStdout, logFile);
    } catch (...) {}

    // 执行指令
    auto results = aip::engine::execute(input);
    int maxLimit = aip::configure::getInt("max_limit");
    if (maxLimit <= 0) maxLimit = 20000;
    results = aip::engine::applyMaxLimit(results, maxLimit);

    // 输出结果
    std::string outputFormat = aip::configure::getString("output_format");
    if (outputFormat == "json") {
        // AIP 格式输出（默认），marshal 生成 AIP 文本
        std::string output = aip::engine::marshal(results);
        std::cout << output;
    } else {
        std::string output = aip::engine::marshal(results);
        std::cout << output;
    }

    return 0;
}