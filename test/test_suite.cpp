// test_suite.cpp — lep-cpp 多维度测试套件（修正版）
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "engine/global.h"
#include "engine/encoding.h"
#include "engine/extract.h"
#include "engine/marshal.h"
#include "engine/truncate.h"
#include "engine/workspace.h"
#include "configure/configure.h"

namespace fs = std::filesystem;

static int g_pass = 0;
static int g_fail = 0;
static int g_total = 0;

static void check(bool cond, const std::string& name, const std::string& detail = "") {
    ++g_total;
    if (cond) {
        ++g_pass;
        std::cout << "PASS  " << name << "\n";
    } else {
        ++g_fail;
        std::cout << "FAIL  " << name;
        if (!detail.empty()) std::cout << "  [" << detail << "]";
        std::cout << "\n";
    }
}

static std::string dataOf(const lep::engine::Result& r) {
    if (!r.data.has_value()) return "";
    if (r.data.type() == typeid(std::string)) return std::any_cast<std::string>(r.data);
    return "";
}

static lep::engine::Result runOne(const std::string& input) {
    auto rs = lep::engine::execute(input);
    if (rs.empty()) return lep::engine::Result::error("", "no result");
    return rs[0];
}

static void writeFile(const std::string& rel, const std::string& content) {
    std::string abs = lep::engine::resolvePath(rel);
    fs::create_directories(fs::path(abs).parent_path());
    std::ofstream f(abs, std::ios::binary | std::ios::trunc);
    f.write(content.data(), static_cast<std::streamsize>(content.size()));
}

static std::string readFile(const std::string& rel) {
    std::ifstream f(lep::engine::resolvePath(rel), std::ios::binary);
    if (!f) return "";
    std::ostringstream oss;
    oss << f.rdbuf();
    return oss.str();
}

// ---------- A. 协议解析层 ----------
static void testProtocolLayer() {
    std::cout << "\n=== A. 协议解析层 ===\n";

    check(lep::engine::hasCommand("read"), "A1-1 read 已注册");

    auto r = runOne("make#p01:./t/a#b.txt");
    check(r.code == "20", "A1-2 主参数含 # 可被解析", r.code + " " + r.text);

    r = runOne("read#a:./x");
    check(r.code == "40" && r.text.find("invalid transaction id") != std::string::npos,
          "A2-1 1 位 id 返回明确错误", r.code + " " + r.text);

    r = runOne("uname#ab:");
    check(r.code == "20", "A3-1 2 位 id 合法", r.code + " " + r.text);

    r = runOne("read#q01?");
    check(r.code == "20" && dataOf(r).find("读取文件") != std::string::npos,
          "A4-1 cmd#id? 返回内置说明", r.code);

    r = runOne("notexist#q02?");
    check(r.code == "41", "A4-2 查询不存在指令返回 41", r.code);

    r = runOne("uname#c01:");
    check(r.cmd == "uname", "A5-1 Result.cmd 已填充", r.cmd);

    r = runOne("sys.uname#n01:");
    check(r.code == "20" && r.cmd == "uname", "A6-1 命名空间被剥离", r.cmd);

    r = runOne("make#s01@sx:\nabc\nsx");
    check(r.code == "20", "A7-1 2 位 sentry 合法", r.code + " " + r.text);

    r = runOne("make#s02@x:\nabc\nx");
    check(r.code == "40", "A7-2 1 位 sentry 非法", r.code);

    r = runOne("make#s03@sx:\nabc");
    check(r.code == "40" && r.text.find("not closed") != std::string::npos,
          "A8-1 未闭合哨兵块返回 40", r.code + " " + r.text);

    auto ir = lep::engine::inspect("uname#i01:\nnotexist#i02:");
    check(ir.size() == 2 && ir[0].code == "20" && ir[1].code == "41",
          "A9-1 inspect 返回逐条结果");

    lep::engine::setAllowedCommands({"uname"});
    r = runOne("read#w01:./x");
    check(r.code == "45", "A10-1 白名单拦截返回 45", r.code);
    lep::engine::setAllowedCommands({});

    auto ext = lep::engine::extractCommands(
        "前置文本\nuname#e01:\n中间文本\nuname#e02:");
    check(ext.first.size() == 2, "A11-1 ExtractCommands 提取 2 条指令",
          std::to_string(ext.first.size()));

    auto rs = lep::engine::execute("say#sp01:hello\nuname#sp02:");
    check(rs.size() == 1 && rs[0].cmd == "uname", "A12-1 say 单工不进结果集",
          std::to_string(rs.size()));
}

// ---------- B. 编码层 ----------
static void testEncodingLayer() {
    std::cout << "\n=== B. 编码层 ===\n";

    // 简中字符集用例（Big5 不支持简体，单独用繁体）
    struct Case { const char* enc; const char* content; const char* name; };
    Case cases[] = {
        {"utf-8",    "中文测试ABC", "B1-1 UTF-8"},
        {"gbk",      "中文测试ABC", "B1-2 GBK"},
        {"gb2312",   "中文测试ABC", "B1-3 GB2312"},
        {"gb18030",  "中文测试ABC", "B1-4 GB18030"},
        {"big5",     "中文測試ABC", "B1-5 Big5（繁体）"},
        {"utf-16",   "中文测试ABC", "B1-6 UTF-16"},
        {"utf-16be", "中文测试ABC", "B1-7 UTF-16BE"},
    };

    for (const auto& c : cases) {
        std::string content = c.content;
        std::string path = "./enc/" + std::string(c.enc) + ".txt";
        std::string input = "make#b01:" + path + "\nencoding:" + c.enc +
                            "\ntext@sb1:\n" + content + "\nsb1";
        auto r = runOne(input);
        bool writeOk = (r.code == "20");

        std::string readInput = "read#b02:" + path + "\nencoding:" + c.enc;
        auto rr = runOne(readInput);
        bool readOk = (rr.code == "20" && dataOf(rr) == content);

        check(writeOk && readOk, c.name, r.code + "/" + rr.code);
    }

    auto r = runOne("make#b03:./enc/x.txt\nencoding:koi8-r\ntext@sb2:\nabc\nsb2");
    check(r.code == "40" && r.text.find("unsupported encoding") != std::string::npos,
          "B2-1 不支持的编码返回 40", r.code + " " + r.text);

    {
        std::string raw = readFile("./enc/utf-16.txt");
        check(raw.size() >= 2 &&
                  (static_cast<unsigned char>(raw[0]) == 0xFF ||
                   static_cast<unsigned char>(raw[0]) == 0xFE),
              "B3-1 UTF-16 写入带 BOM", std::to_string(raw.size()) + " bytes");
    }
}

// ---------- C. 文件指令 ----------
static void testFileCommands() {
    std::cout << "\n=== C. 文件指令 ===\n";

    auto r = runOne("make#f01:./tf/dir1/");
    check(r.code == "20" && !dataOf(r).empty() && dataOf(r).back() == '/',
          "C1-1 make 创建目录补 / 后缀", dataOf(r));

    r = runOne("make#f02:./tf/a.txt\ntext@sf1:\nL1\nL2\nL3\nsf1");
    check(r.code == "20", "C1-2 make 创建文件并写入", r.code);

    r = runOne("make#f03@sf2:\n./tf/b1/\n./tf/b2/\nsf2");
    check(r.code == "20" && dataOf(r).find("b1/") != std::string::npos &&
              dataOf(r).find("b2/") != std::string::npos,
          "C1-3 make 批量创建目录", dataOf(r));

    r = runOne("read#f04:./tf/a.txt\nspan:2,3");
    check(r.code == "20" && dataOf(r) == "L2\nL3", "C2-1 read span 2,3", dataOf(r));

    r = runOne("read#f05:./tf/a.txt\nspan:2,");
    check(r.code == "20" && dataOf(r) == "L2\nL3", "C2-2 read span 2,", dataOf(r));

    writeFile("./tf/cn.txt", "中文测试ABC");
    r = runOne("read#f06:./tf/cn.txt\nrange:1,2");
    check(r.code == "20" && dataOf(r) == "中文", "C2-3 read range 按字符切分", dataOf(r));

    r = runOne("read#f07:./tf/a.txt\nspan:1,2\nrange:1,2");
    check(r.code == "40" && r.text.find("mutually exclusive") != std::string::npos,
          "C2-4 span 与 range 互斥", r.code);

    r = runOne("read#f08:./tf/nope.txt");
    check(r.code == "42", "C2-5 read 文件不存在返回 42", r.code);

    r = runOne("read#f09@sf3:\n./tf/a.txt\n./tf/cn.txt\nsf3");
    check(r.code == "20" && dataOf(r).find("--- ./tf/a.txt ---") != std::string::npos,
          "C2-6 read 批量读取", r.code);

    r = runOne("write#f10:./tf/a.txt\ntext@sf4:\nX1\nX2\nsf4");
    check(r.code == "20" && readFile("./tf/a.txt") == "X1\nX2", "C3-1 write 全量覆盖");

    writeFile("./tf/span.txt", "A\nB\nC\nD");
    r = runOne("write#f11:./tf/span.txt\nspan:2,3\ntext@sf5:\nMID\nsf5");
    check(r.code == "20" && readFile("./tf/span.txt") == "A\nMID\nD", "C3-2 write span 替换",
          readFile("./tf/span.txt"));

    // range:3,5 表示第 3~5 个字符（"234"）被替换为 "AB"，结果 01AB56789
    writeFile("./tf/range.txt", "0123456789");
    r = runOne("write#f12:./tf/range.txt\nrange:3,5\ntext@sf6:\nAB\nsf6");
    check(r.code == "20" && readFile("./tf/range.txt") == "01AB56789",
          "C3-3 write range 字符区间", readFile("./tf/range.txt"));

    r = runOne("write#f13:./tf/nope.txt\ntext@sf7:\nx\nsf7");
    check(r.code == "42", "C3-4 write 文件不存在返回 42", r.code);

    writeFile("./tf/ap.txt", "A");
    r = runOne("append#f14:./tf/ap.txt\ntext@sf8:\nB\nC\nsf8");
    check(r.code == "20" && readFile("./tf/ap.txt") == "A\nB\nC", "C4-1 append 追加多行",
          readFile("./tf/ap.txt"));

    writeFile("./tf/in.txt", "L1\nL2\nL3");
    r = runOne("insert#f15:./tf/in.txt\nlines:+1\ntext@sf9:\nNEW\nsf9");
    check(r.code == "20" && readFile("./tf/in.txt") == "L1\nNEW\nL2\nL3",
          "C5-1 insert 行后插入", readFile("./tf/in.txt"));

    writeFile("./tf/in2.txt", "L1\nL2");
    r = runOne("insert#f16:./tf/in2.txt\nlines:-2\ntext@sf10:\nNEW\nsf10");
    check(r.code == "20" && readFile("./tf/in2.txt") == "L1\nNEW\nL2",
          "C5-2 insert 行前插入", readFile("./tf/in2.txt"));

    writeFile("./tf/in3.txt", "ABCDEF");
    r = runOne("insert#f17:./tf/in3.txt\nlines:-1,3\ntext@sf11:\nXY\nsf11");
    check(r.code == "20" && readFile("./tf/in3.txt") == "ABXYCDEF",
          "C5-3 insert 列级插入", readFile("./tf/in3.txt"));

    writeFile("./tf/rp.txt", "hello world\nhello go");
    r = runOne("replace#f18:./tf/rp.txt\nraw@sf12:\nhello\nsf12\nnew@sf13:\nHI\nsf13");
    check(r.code == "20" && readFile("./tf/rp.txt") == "HI world\nHI go",
          "C6-1 replace 全局替换", readFile("./tf/rp.txt"));

    writeFile("./tf/rp2.txt", "A\nB\nC");
    r = runOne("replace#f19:./tf/rp2.txt\nspan:2,2\nraw@sf14:\nB\nsf14\nnew@sf15:\nBB\nsf15");
    check(r.code == "20" && readFile("./tf/rp2.txt") == "A\nBB\nC",
          "C6-2 replace span 限定范围", readFile("./tf/rp2.txt"));

    writeFile("./tf/rp3.txt", "L1\r\nL2\r\nL3");
    r = runOne("replace#f20:./tf/rp3.txt\nraw@sf16:\nL2\nsf16\nnew@sf17:\nXX\nsf17");
    check(r.code == "20" && readFile("./tf/rp3.txt").find("XX") != std::string::npos,
          "C6-3 replace CRLF 归一化匹配", r.code + " " + r.text);

    writeFile("./tf/rp4.txt", "abc");
    r = runOne("replace#f21:./tf/rp4.txt\nraw@sf18:\nzzz\nsf18\nnew@sf19:\nyyy\nsf19");
    check(r.code == "40" && r.text.find("no match") != std::string::npos,
          "C6-4 replace 无匹配返回 40", r.code + " " + r.text);

    writeFile("./tf/rpdir/x.txt", "foo");
    writeFile("./tf/rpdir/y.txt", "foo");
    r = runOne("replace#f22:./tf/rpdir/\nraw@sf20:\nfoo\nsf20\nnew@sf21:\nbar\nsf21");
    check(r.code == "20" && dataOf(r) == "replaced 2 files", "C6-5 replace 递归目录",
          dataOf(r));

    r = runOne("copy#f23:./tf/a.txt\nto:./tf/a_copy.txt");
    check(r.code == "20" && fs::exists(lep::engine::resolvePath("./tf/a_copy.txt")),
          "C7-1 copy 文件", r.code);

    r = runOne("move#f24:./tf/a_copy.txt\nto:./tf/a_moved.txt");
    check(r.code == "20" && fs::exists(lep::engine::resolvePath("./tf/a_moved.txt")),
          "C7-2 move 文件", r.code);

    r = runOne("rename#f25:./tf/a_moved.txt\nto:./tf/a_renamed.txt");
    check(r.code == "20" && fs::exists(lep::engine::resolvePath("./tf/a_renamed.txt")),
          "C7-3 rename 文件", r.code);

    r = runOne("list#f26:./tf/");
    check(r.code == "20" && dataOf(r).find("a.txt") != std::string::npos,
          "C8-1 list 列出目录", r.code);

    r = runOne("list#f27:./tf/\nargs:l");
    check(r.code == "20" && (dataOf(r).find("-rw") != std::string::npos ||
                             dataOf(r).find("drw") != std::string::npos),
          "C8-2 list 长格式", r.code);

    r = runOne("tree#f28:./tf/");
    check(r.code == "20" && (dataOf(r).find("├──") != std::string::npos ||
                             dataOf(r).find("└──") != std::string::npos),
          "C8-3 tree 树形展示", r.code);

    r = runOne("stat#f29:./tf/a.txt");
    check(r.code == "20" && dataOf(r).find("Name: a.txt") != std::string::npos,
          "C8-4 stat 元信息", r.code);

    r = runOne("stat#f30:./tf/nope.txt");
    check(r.code == "42", "C8-5 stat 不存在返回 42", r.code);

    r = runOne("find#f31:./tf/\nname:*.txt");
    check(r.code == "20" && dataOf(r).find("a.txt") != std::string::npos,
          "C9-1 find 通配符文件名匹配", r.code + " " + r.text);

    writeFile("./tf/findc.txt", "unique_keyword_xyz");
    r = runOne("find#f32:./tf/\ntext:unique_keyword_xyz");
    check(r.code == "20" && dataOf(r).find("findc.txt") != std::string::npos,
          "C9-2 find 内容匹配", r.code);

    r = runOne("find#f33:./tf/");
    check(r.code == "40", "C9-3 find 缺参数返回 40", r.code);

    r = runOne("zip#f34:./tf/\nto:./tf_archive.zip");
    check(r.code == "20" && fs::exists(lep::engine::resolvePath("./tf_archive.zip")),
          "C10-1 zip 压缩目录", r.code + " " + r.text);

    // 与 Go 版一致：以 src 为基准做 Rel，压缩包内为扁平结构
    r = runOne("unzip#f35:./tf_archive.zip\nto:./tf_unzip/");
    check(r.code == "20" && fs::exists(lep::engine::resolvePath("./tf_unzip/a.txt")),
          "C10-2 unzip 解压", r.code + " " + r.text);

    r = runOne("zip#f36:./tf/a.txt\nto:./tf_file.tar\nformat:tar");
    check(r.code == "20" && fs::exists(lep::engine::resolvePath("./tf_file.tar")),
          "C10-3 zip 生成 tar 格式", r.code);

    r = runOne("unzip#f37:./tf_file.tar\nto:./tf_tar_unzip/");
    check(r.code == "20" && fs::exists(lep::engine::resolvePath("./tf_tar_unzip/a.txt")),
          "C10-4 unzip 解压 tar", r.code + " " + r.text);

    r = runOne("make#f38:./tf/todelete.txt\ntext@sf22:\nbye\nsf22");
    check(r.code == "20", "C11-1 准备待删除文件", r.code);
    r = runOne("delete#f39:./tf/todelete.txt");
    check(r.code == "20" && dataOf(r).find("moved to trash") != std::string::npos,
          "C11-2 delete 移入回收站", dataOf(r));

    r = runOne("delete#f40:./tf/nope.txt");
    check(r.code == "42", "C11-3 delete 不存在返回 42", r.code);

    r = runOne("delete#f41:./tf/b1/");
    check(r.code == "20", "C11-4 delete 目录", dataOf(r));
}

// ---------- D. 文本处理指令 ----------
static void testTextCommands() {
    std::cout << "\n=== D. 文本处理指令 ===\n";

    writeFile("./tt/p1.txt", "AAA");
    writeFile("./tt/p2.txt", "BBB");
    auto r = runOne("pipe#t01:./tt/out.txt\ntext@st1:\nread#r1:./tt/p1.txt\nread#r2:./tt/p2.txt\nst1");
    check(r.code == "20" && readFile("./tt/out.txt") == "AAA\nBBB",
          "D1-1 pipe 合并子指令结果", readFile("./tt/out.txt"));

    writeFile("./tt/r1.txt", "abc123def456");
    r = runOne("regex#t02:(\\d+)\ntext@st2:\nread#r3:./tt/r1.txt\nst2");
    check(r.code == "20" && dataOf(r) == "123\n456", "D2-1 regex 提取数字", dataOf(r));

    // 用不可能出现的模式，避免 uname 输出中 amd64 的 64 被匹配
    r = runOne("regex#t03:(zzz\\d+)\ntext@st3:\nuname#r4:\nst3");
    check(r.code == "20" && dataOf(r).empty(), "D2-2 regex 无匹配返回空", dataOf(r));

    writeFile("./tt/l1.txt", "12345");
    r = runOne("length#t04@sl4:\nread#r5:./tt/l1.txt\nsl4");
    check(r.code == "20" && dataOf(r) == "5", "D3-1 length 计算 data 长度", dataOf(r));

    // when 返回结果的 id 会被外层指令 id 覆盖，故以 data 内容区分分支
    r = runOne("when#t05@sw5:\nuname#c1:\nsw5\nif:[c1.code]==20\nthen:version#c2:\nelse:uname#c3:");
    check(r.code == "20" && dataOf(r) == "1.4.6", "D4-1 when 条件成立走 then", dataOf(r));

    r = runOne("when#t06@sw6:\nuname#c1:\nsw6\nif:[c1.code]==99\nthen:version#c2:\nelse:uname#c3:");
    check(r.code == "20" && dataOf(r).find("os:") != std::string::npos,
          "D4-2 when 条件不成立走 else", dataOf(r));

    // ==* 表示字段非空，!=* 表示字段为空（与 Go 版语义一致）
    r = runOne("when#t07@sw7:\nuname#c1:\nsw7\nif:[c1.code]==20&&[c1.data]==*\nthen:version#c2:");
    check(r.code == "20" && dataOf(r) == "1.4.6", "D4-3 when 支持 && 组合", dataOf(r));

    r = runOne("when#t08a@sw9:\nuname#c1:\nsw9\nif:[c1.data]!=*\nthen:version#c2:\nelse:uname#c3:");
    check(r.code == "20" && dataOf(r).find("os:") != std::string::npos,
          "D4-5 when !=* 表示字段为空", dataOf(r));

    r = runOne("when#t08@sw8:\nuname#c1:\nsw8\nif:[c1.code]!=20\nthen:version#c2:\nelse:uname#c3:");
    check(r.code == "20" && dataOf(r).find("os:") != std::string::npos,
          "D4-4 when 支持 != 运算", dataOf(r));

    {
        std::string abs = lep::engine::resolvePath("./tt/run.lep");
        fs::create_directories(fs::path(abs).parent_path());
        std::ofstream f(abs);
        f << "uname#ru1:\n";
        f.close();
    }
    r = runOne("run#t09:./tt/run.lep");
    check(r.code == "20" && dataOf(r).find("os:") != std::string::npos,
          "D5-1 run 执行指令文件", r.code);
}

// ---------- E. 执行指令 ----------
static void testExecCommands() {
    std::cout << "\n=== E. 执行指令 ===\n";

    auto r = runOne("execute#x01:echo hello_exec");
    check(r.code == "20" && dataOf(r).find("hello_exec") != std::string::npos,
          "E1-1 execute 基本执行", r.code + " " + dataOf(r));

    r = runOne("execute#x02:echo done\ncwd:./");
    check(r.code == "20" && dataOf(r).find("done") != std::string::npos,
          "E1-2 execute 指定 cwd", r.code);

    r = runOne("execute#x03:exit 1");
    check(r.code == "52", "E1-3 execute 非零退出返回 52", r.code);

    r = runOne("execute#x04:ping -n 5 127.0.0.1\ntimeout:100ms");
    check(r.code == "50", "E1-4 execute 超时返回 50", r.code + " " + r.text);

    r = runOne("execute#x05:echo async_test\nasync:true");
    check(r.code == "10", "E1-5 execute 异步返回 10", r.code);

    r = runOne("execute#x06:echo x\ncwd:./not_exist_dir");
    check(r.code == "40" && r.text.find("cwd not found") != std::string::npos,
          "E1-6 execute 无效 cwd 返回 40", r.code);

    // cwd 生效验证：在不同目录执行，输出应为该目录路径
    r = runOne("execute#x06a:cd\ncwd:./tf");
    check(r.code == "20" && dataOf(r).find("tf") != std::string::npos,
          "E1-7 execute cwd 参数生效", r.code + " " + dataOf(r));

    r = runOne("terminal#x07:echo hello_term");
    check(r.code == "20" && dataOf(r).find("hello_term") != std::string::npos,
          "E2-1 terminal 基本执行", r.code);

    r = runOne("terminal#x08:exit 2");
    check(r.code == "52", "E2-2 terminal 非零退出返回 52", r.code);

    r = runOne("terminal#x09:ping -n 5 127.0.0.1\ntimeout:100ms");
    check(r.code == "50", "E2-3 terminal 超时返回 50", r.code);

    check(lep::engine::hasCommand("execute") && lep::engine::hasCommand("terminal"),
          "E3-1 execute 与 terminal 均已注册");
}

// ---------- F. 系统与管理指令 ----------
static void testSystemCommands() {
    std::cout << "\n=== F. 系统与管理指令 ===\n";

    auto r = runOne("uname#s01:");
    check(r.code == "20" && dataOf(r).find("os:") != std::string::npos &&
              dataOf(r).find("arch:") != std::string::npos,
          "F1-1 uname 返回 os 与 arch", dataOf(r));

    r = runOne("version#s02:");
    check(r.code == "20" && dataOf(r) == "1.4.6", "F1-2 version 返回版本号", dataOf(r));

    r = runOne("help#s03:");
    check(r.code == "42" || r.code == "20", "F1-3 help 读取文档", r.code);

    r = runOne("power#s04:unknown_op");
    check(r.code == "40" && r.text.find("unknown operation") != std::string::npos,
          "F2-1 power 未知操作返回 40", r.code);

    r = runOne("daemon#s05:list");
    check(r.code == "20", "F3-1 daemon list", r.code);

    r = runOne("daemon#s06:start\ncwd:./\ncmd:ping -n 10 127.0.0.1");
    check(r.code == "20" && dataOf(r).find("PID:") != std::string::npos,
          "F3-2 daemon start 返回 PID 行", dataOf(r));

    std::string pidLine = dataOf(r);
    std::string pid;
    {
        size_t p = pidLine.find("PID: ");
        if (p != std::string::npos) {
            size_t e = pidLine.find(' ', p + 5);
            if (e == std::string::npos) e = pidLine.find('|', p + 5);
            pid = pidLine.substr(p + 5, e - (p + 5));
        }
    }
    if (!pid.empty()) {
        r = runOne("daemon#s07:status\npid:" + pid);
        check(r.code == "20" && dataOf(r).find("Status:") != std::string::npos,
              "F3-3 daemon status", dataOf(r));
    } else {
        check(false, "F3-3 daemon status", "no pid");
    }

    r = runOne("daemon#s08:kill-all");
    check(r.code == "20" || r.code == "40", "F3-4 daemon kill-all", r.code);

    r = runOne("doc#s09:\nupsert:./test/doc1.md\ndescribe:测试文档\ncontent@sd1:\n这是测试内容\nsd1");
    check(r.code == "20", "F4-1 doc upsert", r.code);

    r = runOne("doc#s10:\nread:./test/doc1.md");
    check(r.code == "20" && dataOf(r).find("这是测试内容") != std::string::npos,
          "F4-2 doc read", r.code);

    r = runOne("doc#s11:测试内容");
    check(r.code == "20" && dataOf(r).find("doc1.md") != std::string::npos,
          "F4-3 doc 全文检索", dataOf(r));

    r = runOne("doc#s12:");
    check(r.code == "20" && dataOf(r).find("doc1.md") != std::string::npos,
          "F4-4 doc 列表", r.code);

    r = runOne("doc#s13:\nrename:./test/doc1.md\nto:./test/doc2.md");
    check(r.code == "20", "F4-5 doc rename", r.code);

    r = runOne("doc#s14:\ndelete:./test/doc2.md");
    check(r.code == "20", "F4-6 doc delete", r.code);

    r = runOne("knowledge#s15:");
    check(r.code == "20", "F4-7 knowledge 别名可用", r.code);

    r = runOne("task#s16:\nname:测试任务\ndetail@sd2:\n任务详情\nsd2");
    check(r.code == "20" && !dataOf(r).empty(), "F5-1 task 创建", dataOf(r));

    std::string taskID = dataOf(r);
    if (!taskID.empty()) {
        r = runOne("task#s17:" + taskID);
        check(r.code == "20" && dataOf(r).find("测试任务") != std::string::npos,
              "F5-2 task 查看", r.code);

        r = runOne("task#s18:" + taskID + "\nadd@sd3:\n子进度1\nsd3");
        check(r.code == "20", "F5-3 task 新增进度", r.code);

        r = runOne("task#s19:" + taskID + "\ndestroy:task");
        check(r.code == "20", "F5-4 task 销毁", r.code);
    }

    writeFile("./ts/perm.txt", "x");
    r = runOne("chmod#s20:0644\nfile:./ts/perm.txt");
    check(r.code == "20", "F6-1 chmod", r.code);
}

// ---------- G. 序列化与截断 ----------
static void testMarshalTruncate() {
    std::cout << "\n=== G. 序列化与截断 ===\n";

    {
        lep::engine::Result r = lep::engine::Result::success("id1", std::string("hello"));
        r.cmd = "uname";
        std::string out = lep::engine::marshal(std::any(std::vector<lep::engine::Result>{r}));
        check(out.find("cmd:uname") != std::string::npos &&
                  out.find("id:id1") != std::string::npos &&
                  out.find("code:20") != std::string::npos &&
                  out.find("data:hello") != std::string::npos,
              "G1-1 单行 data 序列化", out);
    }

    {
        lep::engine::Result r = lep::engine::Result::success("id2", std::string("L1\nL2"));
        std::string out = lep::engine::marshal(std::any(std::vector<lep::engine::Result>{r}));
        check(out.find("data@") != std::string::npos, "G1-2 多行 data 走哨兵", out);
    }

    {
        lep::engine::Result r = lep::engine::Result::success("id3", std::string("x"));
        std::string out = lep::engine::marshal(std::any(std::vector<lep::engine::Result>{r}));
        check(out.find("cmd:") == std::string::npos, "G1-3 空 cmd 不输出", out);
    }

    {
        std::vector<lep::engine::Result> rs;
        for (int i = 0; i < 10; ++i) {
            rs.push_back(lep::engine::Result::success(
                "t" + std::to_string(i), std::string(1000, 'A')));
        }
        auto out = lep::engine::applyMaxLimit(rs, 3000);
        bool anyTruncated = false;
        for (const auto& r : out) if (r.truncated) anyTruncated = true;
        check(anyTruncated, "G2-1 超限触发截断");

        int nonEmpty = 0;
        for (const auto& r : out) {
            if (r.data.has_value() && r.data.type() == typeid(std::string) &&
                !std::any_cast<std::string>(r.data).empty()) {
                ++nonEmpty;
            }
        }
        check(nonEmpty < 10, "G2-2 截断后部分 data 被省略", std::to_string(nonEmpty));
    }

    {
        std::string cn;
        for (int i = 0; i < 1000; ++i) cn += "中";
        std::vector<lep::engine::Result> rs;
        rs.push_back(lep::engine::Result::success("u1", cn));
        auto out = lep::engine::applyMaxLimit(rs, 200);
        if (!out.empty() && out[0].data.has_value() &&
            out[0].data.type() == typeid(std::string)) {
            std::string s = std::any_cast<std::string>(out[0].data);
            bool ok = true;
            if (!s.empty()) {
                size_t i = s.size();
                while (i > 0 && (static_cast<unsigned char>(s[i - 1]) & 0xC0) == 0x80) --i;
                if (i > 0) {
                    unsigned char lead = static_cast<unsigned char>(s[i - 1]);
                    size_t need = 1;
                    if ((lead & 0xE0) == 0xC0) need = 2;
                    else if ((lead & 0xF0) == 0xE0) need = 3;
                    else if ((lead & 0xF8) == 0xF0) need = 4;
                    if (s.size() - (i - 1) != need) ok = false;
                }
            }
            check(ok, "G2-3 截断保持 UTF-8 完整", std::to_string(s.size()));
        } else {
            check(false, "G2-3 截断保持 UTF-8 完整", "no data");
        }
    }
}

// ---------- H. 配置与路径 ----------
static void testConfigPath() {
    std::cout << "\n=== H. 配置与路径 ===\n";

    std::string ws = lep::engine::workspaceDir();
    check(!ws.empty() && fs::path(ws).is_absolute(), "H1-1 workspaceDir 返回绝对路径", ws);

    std::string abs = lep::engine::resolvePath("./abc.txt");
    check(fs::path(abs).is_absolute(), "H1-2 resolvePath 返回绝对路径", abs);

    std::string given = (fs::path(ws) / "x.txt").string();
    std::string resolved = lep::engine::resolvePath(given);
    check(fs::path(resolved) == fs::path(given).lexically_normal(),
          "H1-3 绝对路径原样返回", resolved);

    std::string outside = (fs::path(ws).parent_path().parent_path() / "outside.txt").string();
    std::string rel = lep::engine::toRelativePath(outside);
    check(rel == outside || rel.find("..") == std::string::npos,
          "H1-4 越界路径不输出 ../..", rel);

    std::string wd = lep::engine::resolveWorkdirPath("./");
    check(fs::path(wd).is_absolute(), "H1-5 resolveWorkdirPath 返回绝对路径", wd);

    check(!lep::configure::getString("workspace").empty(), "H2-1 workspace 配置可读");
    check(lep::configure::getInt("max_limit") > 0, "H2-2 max_limit 配置可读");
    check(lep::configure::getInt("trash_limit") > 0, "H2-3 trash_limit 配置可读");
}

// ---------- I. 回归用例 ----------
static void testRegression() {
    std::cout << "\n=== I. 回归用例 ===\n";

    lep::configure::set("mode", std::string("single"));
    auto rs = lep::engine::execute("uname#rg1:\nuname#rg2:");
    check(rs.size() == 1, "I1-1 mode=single 只执行首条", std::to_string(rs.size()));
    lep::configure::set("mode", std::string("multi"));

    lep::configure::set("on_error", std::string("stop"));
    rs = lep::engine::execute("read#rg3:./not_exist\nuname#rg4:");
    bool hasSkipped = false;
    for (const auto& r : rs) {
        if (r.code == "40" && r.text.find("skipped") != std::string::npos) hasSkipped = true;
    }
    check(hasSkipped, "I1-2 on_error=stop 标记 skipped");
    lep::configure::set("on_error", std::string("continue"));

    rs = lep::engine::execute("read#rg5:./not_exist\nuname#rg6:");
    bool hasUname = false;
    for (const auto& r : rs) if (r.cmd == "uname" && r.code == "20") hasUname = true;
    check(hasUname, "I1-3 on_error=continue 继续执行");

    rs = lep::engine::execute("这不是指令\nuname#rg7:");
    check(rs.size() == 1 && rs[0].cmd == "uname", "I1-4 非指令行静默跳过",
          std::to_string(rs.size()));

    rs = lep::engine::execute("");
    check(rs.empty(), "I1-5 空输入返回空结果");

    {
        auto r = lep::engine::executeSingle("uname#rg8:");
        check(r.code == "20", "I1-6 executeSingle 返回首条", r.code);
    }

    auto names = lep::engine::listCommands();
    std::vector<std::string> required = {
        "make", "read", "write", "delete", "list", "tree", "stat", "find",
        "replace", "insert", "append", "copy", "move", "rename",
        "zip", "unzip", "execute", "terminal", "daemon", "when", "run",
        "regex", "length", "uname", "power", "doc", "task",
        "fetch", "ftp", "ssh", "chmod", "chown", "pipe",
        "say", "version", "help"
    };
    int missing = 0;
    std::string missingNames;
    for (const auto& n : required) {
        bool found = false;
        for (const auto& x : names) if (x == n) { found = true; break; }
        if (!found) { ++missing; missingNames += n + " "; }
    }
    check(missing == 0, "I1-7 全部必需指令已注册",
          missing == 0 ? "" : "missing: " + missingNames);

    // config / workspace 指令按需求不实现
    check(!lep::engine::hasCommand("config"), "I1-8 config 指令未注册（按需求）");
    check(!lep::engine::hasCommand("workspace"), "I1-9 workspace 指令未注册（按需求）");
}

int main(int argc, char* argv[]) {
    // 与 lep.exe 行为一致：若可执行文件同级目录存在 config/app.yaml，则切换过去，
    // 避免从其他工作目录启动时读不到配置而回退到默认值。
    {
        namespace fsx = std::filesystem;
        try {
            fsx::path exePath = fsx::absolute(fsx::path(argv[0])).parent_path();
            // test_suite.exe 位于 test/ 下，config 在其上级目录
            fsx::path candidates[] = {exePath, exePath.parent_path()};
            for (const auto& base : candidates) {
                if (fsx::exists(base / "config" / "app.yaml")) {
                    fsx::current_path(base);
                    break;
                }
            }
        } catch (...) {
        }
    }

    if (!lep::configure::load("config")) {
        std::cerr << "config load failed\n";
        return 1;
    }

    std::cout << "LEP-CPP 多维度测试套件\n";
    std::cout << "workspace: " << lep::engine::workspaceDir() << "\n";

    testProtocolLayer();
    testEncodingLayer();
    testFileCommands();
    testTextCommands();
    testExecCommands();
    testSystemCommands();
    testMarshalTruncate();
    testConfigPath();
    testRegression();

    std::cout << "\n========================================\n";
    std::cout << "总计: " << g_total << "  通过: " << g_pass
              << "  失败: " << g_fail << "\n";
    if (g_total > 0) {
        std::cout << "通过率: " << (g_pass * 100 / g_total) << "%\n";
    }
    std::cout << "========================================\n";
    return g_fail == 0 ? 0 : 1;
}