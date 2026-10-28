#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "engine/global.h"
#include "engine/marshal.h"
#include "engine/truncate.h"
#include "engine/workspace.h"
#include "configure/configure.h"
#include "logger/logger.h"

int main(int argc, char* argv[]) {
#ifdef _WIN32
    // 关闭 stdout 文本模式转换，避免 \n 被转成 \r\n，保证 AIP 输出字节与 Go 版一致
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    std::string input;
    std::string textArg;
    std::string fileArg;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--text" && i + 1 < argc) {
            textArg = argv[++i];
        } else if (arg == "--file" && i + 1 < argc) {
            fileArg = argv[++i];
        } else if (arg == "--config" && i + 1 < argc) {
            ++i; // 兼容 Go 版参数，当前忽略
        }
    }

    if (!fileArg.empty()) {
        std::ifstream f(fileArg, std::ios::binary);
        if (!f) {
            std::string msg = "code:40\nid:\ntext:read command file failed: " + fileArg + "\n";
            fwrite(msg.data(), 1, msg.size(), stdout);
            return 1;
        }
        std::ostringstream oss;
        oss << f.rdbuf();
        f.close();
        input = oss.str();
    }

    if (input.empty() && !textArg.empty()) input = textArg;

    if (input.empty()) {
        std::ostringstream oss;
        oss << std::cin.rdbuf();
        input = oss.str();
    }

    if (input.empty()) return 0;

    namespace fs = std::filesystem;
    try {
        fs::path exePath = fs::absolute(fs::path(argv[0])).parent_path();
        if (fs::exists(exePath / "config" / "app.yaml")) fs::current_path(exePath);
    } catch (...) {}

    if (!aip::configure::load("config")) {
        std::string msg = "code:40\nid:\ntext:config load failed\n";
        fwrite(msg.data(), 1, msg.size(), stdout);
        return 1;
    }
    std::string ws_ = aip::configure::getString("workspace");
    if (ws_.empty()) {
        std::string msg = "code:40\nid:\ntext:missing workspace\n";
        fwrite(msg.data(), 1, msg.size(), stdout);
        return 1;
    }

    int ml = aip::configure::getInt("max_limit");
    if (ml <= 0) ml = 20000;

    auto ir = aip::engine::inspect(input);
    if (ir.empty()) return 0;

    bool ok = false;
    for (auto& r : ir) if (r.code == "20") { ok = true; break; }

    std::string output;
    if (!ok) {
        ir = aip::engine::applyMaxLimit(ir, ml);
        output = aip::engine::marshal(ir);
    } else {
        aip::logger::initWithConfig(
            aip::configure::getString("log_dir"),
            aip::configure::getString("log_level"),
            aip::configure::getBool("log_stdout"),
            aip::configure::getBool("log_file")
        );
        auto rr = aip::engine::execute(input);
        rr = aip::engine::applyMaxLimit(rr, ml);
        output = aip::engine::marshal(rr);
    }

    fwrite(output.data(), 1, output.size(), stdout);
    return 0;
}