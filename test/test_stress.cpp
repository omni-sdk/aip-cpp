#include <iostream>
#include <fstream>
#include <filesystem>
#include <vector>
#include <string>
#include <thread>
#include <atomic>
#include <chrono>
#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include "configure/configure.h"

namespace fs = std::filesystem;

int pass = 0, fail = 0;

void tcheck(const std::string& name, bool cond) {
    if (cond) { std::cout << "  PASS: " << name << std::endl; pass++; }
    else { std::cout << "  FAIL: " << name << std::endl; fail++; }
}

int main() {
    std::string ws = "./stress_workspace";
    fs::remove_all(ws);
    fs::create_directories(ws);
    lep::configure::set("workspace", ws);
    lep::configure::set("mode", std::string("multi"));
    lep::configure::set("on_error", std::string("continue"));
    lep::engine::setWorkspaceRoot(ws);

    {
        std::ofstream f(ws + "/test.txt");
        for (int i = 0; i < 1000; i++) f << "line " << i << " with content for testing\n";
        f.close();
        std::ofstream f2(ws + "/sample.txt"); f2 << "sample data"; f2.close();
    }

    std::cout << "\n========== 1. 大文件读写测试 ==========" << std::endl;
    auto r1 = lep::engine::execute("read#rd01:./test.txt");
    tcheck("读取1000行文件", !r1.empty() && r1[0].code == "20");

    std::string bigContent(10 * 1024 * 1024, 'X');
    auto r2 = lep::engine::execute("make#mkbig:./bigfile.txt\ntext@bh:\n" + bigContent + "\nbh");
    tcheck("10MB文件创建", !r2.empty() && r2[0].code == "20");
    auto r3 = lep::engine::execute("read#rdbig:./bigfile.txt");
    tcheck("10MB文件读取", !r3.empty() && r3[0].code == "20");

    std::cout << "\n========== 2. 批量操作测试 ==========" << std::endl;
    std::ostringstream batchFiles;
    for (int i = 0; i < 100; i++) batchFiles << "./batch" << i << ".txt\n";
    auto r4 = lep::engine::execute("make#batch:" + batchFiles.str());
    tcheck("批量创建100个文件", !r4.empty() && r4[0].code == "20");
    auto r5 = lep::engine::execute("list#lsbatch:./");
    tcheck("列出100+文件", !r5.empty() && r5[0].code == "20");

    std::ostringstream delBatch;
    for (int i = 0; i < 100; i++) delBatch << "./batch" << i << ".txt\n";
    lep::engine::execute("delete#delb:" + delBatch.str());

    std::cout << "\n========== 3. 并发压力测试 ==========" << std::endl;
    std::atomic<int> conOK{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 40; t++) {
        threads.emplace_back([&, t]() {
            for (int i = 0; i < 5; i++) {
                std::string fn = "./cthread_" + std::to_string(t) + "_" + std::to_string(i) + ".txt";
                auto res = lep::engine::execute("make#t" + std::to_string(t) + "_" + std::to_string(i) + ":" + fn);
                if (!res.empty() && res[0].code == "20") conOK++;
            }
        });
    }
    for (auto& t : threads) t.join();
    tcheck("40线程×5并发创建(" + std::to_string(conOK.load()) + "/200)", conOK.load() >= 150);

    std::ostringstream cleanCon;
    for (int t = 0; t < 40; t++)
        for (int i = 0; i < 5; i++)
            cleanCon << "./cthread_" << t << "_" << i << ".txt\n";
    lep::engine::execute("delete#clconc:" + cleanCon.str());

    std::cout << "\n========== 4. 指令链测试 ==========" << std::endl;
    auto chain = lep::engine::execute(
        "make#c1:./chain.txt\ntext@ct:\nfirst\nct\n"
        "append#c2:./chain.txt\ntext@ca:\nsecond\nca\n"
        "read#c3:./chain.txt\n"
        "pipe#c4:./chain_piped.txt\ntext@cp:\nread#c5:./chain.txt\ncp"
    );
    int chainOK = 0;
    for (auto& r : chain) if (r.code == "20") chainOK++;
    tcheck("4步指令链(" + std::to_string(chainOK) + "/4)", chainOK >= 4);

    std::cout << "\n========== 5. 数据完整性测试 ==========" << std::endl;
    std::string testStr = "IntegrityCheck_" + std::to_string(std::time(nullptr));
    lep::engine::execute("make#int1:./integrity.txt\ntext@it:\n" + testStr + "\nit");
    auto rdBack = lep::engine::execute("read#int2:./integrity.txt");
    std::string rdStr;
    if (!rdBack.empty() && rdBack[0].data.has_value() && rdBack[0].data.type() == typeid(std::string))
        rdStr = std::any_cast<std::string>(rdBack[0].data);
    tcheck("数据完整性", rdStr == testStr);

    std::cout << "\n========== 6. UTF-8多语言测试 ==========" << std::endl;
    std::string utf8 = "你好世界\n日本語テスト\n한국어\n🌍✨\näöüß";
    lep::engine::execute("make#u1:./utf8.txt\ntext@u8:\n" + utf8 + "\nu8");
    auto uRead = lep::engine::execute("read#u2:./utf8.txt");
    std::string uStr;
    if (!uRead.empty() && uRead[0].data.has_value() && uRead[0].data.type() == typeid(std::string))
        uStr = std::any_cast<std::string>(uRead[0].data);
    tcheck("UTF-8多语言", uStr == utf8);

    std::cout << "\n========== 7. 深目录测试 ==========" << std::endl;
    lep::engine::execute("make#deep:./a/b/c/d/e/f/g/h/i/j/k/");
    auto treeRes = lep::engine::execute("tree#tree:./a");
    tcheck("深度嵌套目录", !treeRes.empty() && treeRes[0].code == "20");

    std::cout << "\n========== 8. 查找替换测试 ==========" << std::endl;
    lep::engine::execute("make#fnd1:./finddir/");
    lep::engine::execute("make#fnd2:./finddir/a.txt\ntext@fa:\napple banana\nfnd2");
    lep::engine::execute("make#fnd3:./finddir/b.txt\ntext@fb:\ncherry apple\nfnd3");
    auto findRes = lep::engine::execute("find#fnd:./finddir\ntext:apple");
    tcheck("递归查找文本", !findRes.empty() && findRes[0].code == "20");
    auto replRes = lep::engine::execute("replace#rpl:./finddir\nraw@ra:\napple\nra\nnew@rn:\nMANGO\nrn");
    tcheck("递归替换文本", !replRes.empty() && replRes[0].code == "20");

    std::cout << "\n========== 9. 错误恢复测试 ==========" << std::endl;
    auto recovery = lep::engine::execute(
        "read#err_a:./nonexistent.txt\n"
        "list#err_b:./\n"
        "make#err_c:./after_error.txt\n"
        "read#err_d:./nonexistent2.txt\n"
        "read#err_e:./sample.txt"
    );
    int recOK = 0;
    for (auto& r : recovery) if (r.code == "20") recOK++;
    tcheck("错误恢复(3/5应成功)", recOK >= 3);

    std::cout << "\n========== 10. 性能基准测试 ==========" << std::endl;
    auto start = std::chrono::high_resolution_clock::now();
    for (int i = 0; i < 500; i++) {
        lep::engine::execute("list#perf" + std::to_string(i) + ":./");
    }
    auto end = std::chrono::high_resolution_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
    tcheck("500次list性能(" + std::to_string(ms) + "ms < 10s)", ms < 10000);

    std::error_code ec;
    fs::remove_all(ws, ec);
    
    std::cout << "\n========================================" << std::endl;
    std::cout << "  疯狂测试结果: " << pass << " 通过, " << fail << " 失败" << std::endl;
    std::cout << "========================================" << std::endl;
    return fail > 0 ? 1 : 0;
}