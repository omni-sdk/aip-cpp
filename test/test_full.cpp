#include <iostream>
#include <fstream>
#include <filesystem>
#include <vector>
#include <string>
#include <thread>
#include "engine/global.h"
#include "engine/workspace.h"
#include "configure/configure.h"

namespace fs = std::filesystem;

int main() {
    std::string ws = "./test_workspace";
    fs::remove_all(ws);
    fs::create_directories(ws + "/sub");
    lep::configure::set("workspace", ws);
    lep::configure::set("mode", std::string("multi"));
    lep::configure::set("on_error", std::string("continue"));
    lep::engine::setWorkspaceRoot(ws);

    {
        std::ofstream f(ws + "/test.txt"); f << "hello world\nfoo bar\nhello again"; f.close();
        std::ofstream f2(ws + "/replace_test.txt"); f2 << "old content old"; f2.close();
    }

    int pass = 0, fail = 0;
    auto check = [&](const std::string& name, const std::vector<lep::engine::Result>& res, const std::string& expectedCode = "20") {
        bool ok = !res.empty() && res[0].code == expectedCode;
        if (ok) { std::cout << "  PASS: " << name; pass++; }
        else { std::cout << "  FAIL: " << name; if (!res.empty()) std::cout << " (code:" << res[0].code << " text:" << res[0].text << ")"; fail++; }
        if (!res.empty() && res[0].data.has_value() && res[0].data.type() == typeid(std::string))
            std::cout << " -> " << std::any_cast<std::string>(res[0].data).substr(0, 80);
        std::cout << std::endl;
        return ok;
    };

    std::cout << "\n========== 文件系统命令测试 ==========" << std::endl;
    check("make file", lep::engine::execute("make#mk1:./new_file.txt\ntext@h01:\nfile content\nh01"));
    check("make dir", lep::engine::execute("make#mk2:./new_dir/"));
    check("read file", lep::engine::execute("read#rd1:./test.txt"));
    check("write file", lep::engine::execute("write#wr1:./test.txt\ntext@h02:\noverwritten\nh02"));
    check("append file", lep::engine::execute("append#ap1:./test.txt\ntext@h03:\nappended line\nh03"));
    check("delete file", lep::engine::execute("delete#dl1:./new_file.txt"));
    check("delete dir", lep::engine::execute("delete#dl2:./new_dir/"));
    check("list dir", lep::engine::execute("list#ls1:./"));
    check("stat file", lep::engine::execute("stat#st1:./test.txt"));
    check("tree dir", lep::engine::execute("tree#tr1:./"));
    check("copy file", lep::engine::execute("copy#cp1:./test.txt\nto:./copied.txt"));
    check("move file", lep::engine::execute("move#mv1:./copied.txt\nto:./moved.txt"));
    check("rename file", lep::engine::execute("rename#rn1:./moved.txt\nto:./renamed.txt"));
    check("insert line", lep::engine::execute("insert#ins1:./test.txt\nlines:+1\ntext@h04:\nnew second line\nh04"));
    lep::engine::execute("delete#cl1:./renamed.txt");

    std::cout << "\n========== 查找替换命令测试 ==========" << std::endl;
    check("find by name", lep::engine::execute("find#f1:./\nname:.*\\.txt"));
    check("find by text", lep::engine::execute("find#f2:./\ntext:overwritten"));
    check("replace file", lep::engine::execute("replace#rp1:./replace_test.txt\nraw@h05:\nold\nh05\nnew@h06:\nnew\nh06"));

    std::cout << "\n========== 管道与数据处理测试 ==========" << std::endl;
    check("pipe to file", lep::engine::execute("pipe#p1:./piped.txt\ntext@h07:\nread#pr1:./test.txt\nh07"));
    check("regex match", lep::engine::execute("regex#rg1:[a-z]+\ntext@h08:\nread#pr2:./test.txt\nh08"));
    check("length calc", lep::engine::execute("length#len1:\ntext@h09:\nread#pr3:./test.txt\nh09"));

    std::cout << "\n========== 系统命令测试 ==========" << std::endl;
    check("execute cmd", lep::engine::execute("execute#ex1:echo hello_exec"));
    check("terminal cmd", lep::engine::execute("terminal#tm1:echo hello_term"));
    check("uname", lep::engine::execute("uname#un1:"));
    check("chmod", lep::engine::execute("chmod#cm1:0644\nfile:./test.txt"));
    check("config get", lep::engine::execute("config#cf1:\nkey:mode"));
    check("config set", lep::engine::execute("config#cf2:\nkey:test_key\nvalue:test_val"));
    check("workspace get", lep::engine::execute("workspace#ws1:"));
    check("workspace set", lep::engine::execute("workspace#ws2:./test_workspace"));

    std::cout << "\n========== 进程与电源测试 ==========" << std::endl;
    check("daemon list", lep::engine::execute("daemon#da1:list"));
    // 使用无害的后台命令，避免弹窗
    check("daemon start", lep::engine::execute("daemon#da2:start\ncmd:ping -n 2 127.0.0.1 > nul\nat:./"));
    check("sys_power lock", lep::engine::execute("sys_power#sp1:lock"));
    check("sys_power cancel", lep::engine::execute("sys_power#sp2:cancel"));

    std::cout << "\n========== 逻辑控制测试 ==========" << std::endl;
    check("when if-true", lep::engine::execute("when#wh1:read#whr1:./test.txt\nif:[whr1.code]==20\nthen@h10:\nread#wht1:./test.txt\nh10"));
    check("run lep file", lep::engine::execute("run#ru1:./test.txt"));

    std::cout << "\n========== 网络与远程测试 ==========" << std::endl;
    check("fetch cmd", lep::engine::execute("fetch#fe1:http://localhost"));
    check("ftp login", lep::engine::execute("ftp#ftp1:\nhost:127.0.0.1\nuser:test\npass:test"));
    check("ssh login", lep::engine::execute("ssh#ssh1:\nhost:127.0.0.1\nuser:test\npass:test"));

    std::cout << "\n========== 压缩与归档测试 ==========" << std::endl;
    lep::engine::execute("make#mkz1:./ziptest/");
    lep::engine::execute("make#mkz2:./ziptest/a.txt\ntext@h11:\nzip content\nh11");
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    check("zip", lep::engine::execute("zip#z1:./ziptest\nto:./test.zip"));
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    check("unzip", lep::engine::execute("unzip#uz1:./test.zip\nto:./unzipped"));

    std::cout << "\n========== 知识库与任务测试 ==========" << std::endl;
    check("knowledge upsert", lep::engine::execute("knowledge#kn1:\nupsert:test.md\ncontent@h12:\n# Test Doc\ncontent\nh12"));
    check("knowledge read", lep::engine::execute("knowledge#kn2:\nread:test.md"));
    check("knowledge delete", lep::engine::execute("knowledge#kn3:\ndelete:test.md"));
    check("task create", lep::engine::execute("task#tk1:\nname:test_task\ndetail@h13:\ntest detail\nh13"));
    check("task list", lep::engine::execute("task#tk2:"));

    // 安全清理
    lep::engine::execute("daemon#da3:kill-all");
    try {
        std::error_code ec;
        for (int retry = 0; retry < 3; ++retry) {
            fs::remove_all(ws, ec);
            if (!fs::exists(ws)) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
    } catch (...) {}

    std::cout << "\n========================================" << std::endl;
    std::cout << "  Total: " << pass << " passed, " << fail << " failed" << std::endl;
    std::cout << "========================================" << std::endl;
    return fail > 0 ? 1 : 0;
}