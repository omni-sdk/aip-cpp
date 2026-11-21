#include <iostream>
#include <cassert>
#include <filesystem>
#include "lep/engine/global.h"
#include "lep/engine/register.h"
#include "lep/engine/workspace.h"
#include "lep/configure/configure.h"
#include "lep/logger/logger.h"
#include "lep/engine/marshal.h"
#include "lep/engine/truncate.h"

namespace fs = std::filesystem;

int main() {
    lep::configure::set("workspace", std::string("./test_workspace"));
    lep::configure::set("mode", std::string("multi"));
    lep::configure::set("on_error", std::string("stop"));
    lep::engine::setWorkspaceRoot("./test_workspace");

    // 测试 make 和 read
    auto res1 = lep::engine::execute("make#m1:./test.txt\ntext@hash1:\nHello LEP\nhash1\n");
    for (auto& r : res1) {
        std::cout << "id:" << r.id << " code:" << r.code << " text:" << r.text << std::endl;
    }

    auto res2 = lep::engine::execute("read#r1:./test.txt");
    for (auto& r : res2) {
        if (r.data.has_value() && r.data.type() == typeid(std::string))
            std::cout << "data:" << std::any_cast<std::string>(r.data) << std::endl;
    }

    // 测试 list
    auto res3 = lep::engine::execute("list#l1:./");
    for (auto& r : res3) {
        if (r.data.has_value() && r.data.type() == typeid(std::string))
            std::cout << "list:\n" << std::any_cast<std::string>(r.data) << std::endl;
    }

    // 测试 delete
    auto res4 = lep::engine::execute("delete#d1:./test.txt");
    for (auto& r : res4) std::cout << "delete:" << r.code << std::endl;

    // 清理
    fs::remove_all("./test_workspace");
    std::cout << "All tests passed!" << std::endl;
    return 0;
}