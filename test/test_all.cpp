#include <iostream>
#include <fstream>
#include <filesystem>
#include <cassert>
#include "lep/engine/global.h"
#include "lep/engine/workspace.h"
#include "lep/configure/configure.h"

namespace fs = std::filesystem;

int main() {
    lep::configure::set("workspace", std::string("./test_workspace"));
    lep::configure::set("mode", std::string("multi"));
    lep::configure::set("on_error", std::string("continue"));
    lep::engine::setWorkspaceRoot("./test_workspace");

    int pass = 0, fail = 0;

    fs::create_directories("./test_workspace/sub");
    std::ofstream a("./test_workspace/a.txt"); a << "hello world\nfoo bar\nhello again"; a.close();
    std::ofstream b("./test_workspace/b.txt"); b << "test content\nreplace me here"; b.close();
    std::ofstream c("./test_workspace/sub/c.txt"); c << "nested file\nwith content"; c.close();

    auto test = [&](const std::string& name, bool cond) {
        if (cond) { std::cout << "  PASS: " << name << std::endl; pass++; }
        else { std::cout << "  FAIL: " << name << std::endl; fail++; }
    };

    std::cout << "\n=== Test: make/read/write/delete/list ===" << std::endl;
    auto r1 = lep::engine::execute("make#m1:./test_make.txt\ntext@h1:\ncreated\nh1");
    test("make file", r1.size()>0 && r1[0].code=="20");
    auto r2 = lep::engine::execute("read#r1:./test_make.txt");
    test("read file", r2.size()>0 && std::any_cast<std::string>(r2[0].data)=="created");
    lep::engine::execute("delete#d1:./test_make.txt");

    std::cout << "\n=== Test: find ===" << std::endl;
    auto r3 = lep::engine::execute("find#f1:./\nname:.*\\.txt");
    test("find by name", r3.size()>0 && r3[0].code=="20");
    auto r4 = lep::engine::execute("find#f2:./\ntext:hello");
    test("find by text", r4.size()>0 && r4[0].code=="20");

    std::cout << "\n=== Test: replace ===" << std::endl;
    auto r5 = lep::engine::execute("replace#rp1:./a.txt\nraw@h2:\nhello\nh2\nnew@h3:\nhi\nh3");
    test("replace content", r5.size()>0 && r5[0].code=="20");

    std::cout << "\n=== Test: pipe ===" << std::endl;
    auto r6 = lep::engine::execute("pipe#p1:./piped.txt\ntext@h4:\nread#rr1:./a.txt\nh4");
    test("pipe result to file", r6.size()>0 && r6[0].code=="20");

    std::cout << "\n=== Test: regex ===" << std::endl;
    auto r7 = lep::engine::execute("regex#rg1:\\\\w+\ntext@h5:\nread#rr2:./b.txt\nh5");
    test("regex extract words", r7.size()>0 && r7[0].code=="20");

    std::cout << "\n=== Test: length ===" << std::endl;
    auto r8 = lep::engine::execute("length#len1:\ntext@h6:\nread#rr3:./a.txt\nh6");
    test("length of file", r8.size()>0 && r8[0].code=="20");

    std::cout << "\n=== Test: uname/config/workspace ===" << std::endl;
    auto r9 = lep::engine::execute("uname#u1:");
    test("uname", r9.size()>0 && r9[0].code=="20");
    auto r10 = lep::engine::execute("config#cfg1:\nkey:mode");
    test("config get", r10.size()>0 && r10[0].code=="20");
    auto r11 = lep::engine::execute("workspace#ws1:./test_workspace");
    test("workspace set", r11.size()>0 && r11[0].code=="20");

    fs::remove_all("./test_workspace");
    std::cout << "\n=== Results: " << pass << " passed, " << fail << " failed ===" << std::endl;
    return fail > 0 ? 1 : 0;
}