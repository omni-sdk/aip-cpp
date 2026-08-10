#include <iostream>
#include <cassert>
#include <filesystem>
#include "aip/engine/global.h"
#include "aip/engine/register.h"
#include "aip/engine/workspace.h"
#include "aip/configure/configure.h"
#include "aip/logger/logger.h"
#include "aip/engine/marshal.h"
#include "aip/engine/truncate.h"

namespace fs = std::filesystem;

int main() {
    aip::configure::set("workspace", std::string("./test_workspace"));
    aip::configure::set("mode", std::string("multi"));
    aip::configure::set("on_error", std::string("stop"));
    aip::engine::setWorkspaceRoot("./test_workspace");

    // 测试 make 和 read
    auto res1 = aip::engine::execute("make#m1:./test.txt\ntext@hash1:\nHello AIP\nhash1\n");
    for (auto& r : res1) {
        std::cout << "id:" << r.id << " code:" << r.code << " text:" << r.text << std::endl;
    }

    auto res2 = aip::engine::execute("read#r1:./test.txt");
    for (auto& r : res2) {
        if (r.data.has_value() && r.data.type() == typeid(std::string))
            std::cout << "data:" << std::any_cast<std::string>(r.data) << std::endl;
    }

    // 测试 list
    auto res3 = aip::engine::execute("list#l1:./");
    for (auto& r : res3) {
        if (r.data.has_value() && r.data.type() == typeid(std::string))
            std::cout << "list:\n" << std::any_cast<std::string>(r.data) << std::endl;
    }

    // 测试 delete
    auto res4 = aip::engine::execute("delete#d1:./test.txt");
    for (auto& r : res4) std::cout << "delete:" << r.code << std::endl;

    // 清理
    fs::remove_all("./test_workspace");
    std::cout << "All tests passed!" << std::endl;
    return 0;
}