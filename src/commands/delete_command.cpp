#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include "configure/configure.h"

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

// trashRoot 返回回收站根目录（workspace/.trash）。
std::string trashRoot() {
    return (fs::path(engine::workspaceDir()) / ".trash").string();
}

// 生成时间戳后缀：20261028-212759.941
std::string nowSuffix() {
    auto now = std::chrono::system_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d-%02d%02d%02d.%03d",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec,
                  static_cast<int>(ms % 1000));
    return std::string(buf);
}

// trimTrashByLimit 按修改时间从旧到新清理回收站对象，使对象数量不超过 limit。
void trimTrashByLimit(int limit) {
    if (limit <= 0) return;
    std::error_code ec;
    fs::path root(trashRoot());
    if (!fs::exists(root, ec)) return;

    struct Item {
        std::string name;
        fs::file_time_type modTime;
    };
    std::vector<Item> items;
    for (const auto& entry : fs::directory_iterator(root, ec)) {
        if (ec) break;
        std::error_code iec;
        auto mt = entry.last_write_time(iec);
        if (iec) continue;
        items.push_back({entry.path().filename().string(), mt});
    }
    if (static_cast<int>(items.size()) <= limit) return;

    std::sort(items.begin(), items.end(),
              [](const Item& a, const Item& b) { return a.modTime < b.modTime; });

    int removeCount = static_cast<int>(items.size()) - limit;
    for (int i = 0; i < removeCount; ++i) {
        std::error_code rmEc;
        fs::remove_all(root / items[i].name, rmEc);
    }
}

} // namespace

class DeleteCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "delete: missing path");

        int limit = configure::getInt("trash_limit");

        if (relPath.find('\n') != std::string::npos) return deleteMultiple(relPath, limit);
        return deleteSingle(relPath, limit);
    }

    std::string getMeta() const override {
        return R"(## 删除文件、文件夹（删除的文件可以在.trash文件夹里面找到，只会保留最新50个）
delete

### 参数说明
id:参考id规则
sentry:参考sentry规则
path:目标路径；末尾/=文件夹，无/=文件

### 示例
- # 删除 ./hello.txt 文件
delete#c8gh2p:./hello.txt

- # 删除 ./test 文件夹以及内部全部内容
delete#c8gh2p:./test/

- # 批量删除多个文件、文件夹
delete#c8gh7s@998s5a:
./template1/
./template2/
./hello.txt
998s5a)";
    }

private:
    engine::Result deleteSingle(const std::string& relPath, int limit) {
        std::string path = engine::resolvePath(relPath);

        std::error_code ec;
        if (!fs::exists(path, ec)) {
            engine::Result r = engine::Result::error("", "delete: path does not exist: " + relPath, "42");
            return r;
        }

        bool isDir = fs::is_directory(path, ec);

        if (limit <= 0) return deletePermanent(path, isDir);
        return deleteToTrash(relPath, path, isDir, limit);
    }

    engine::Result deletePermanent(const std::string& path, bool isDir) {
        std::error_code ec;
        fs::remove_all(path, ec);
        if (ec) return engine::Result::error("", "delete failed: " + ec.message());

        std::string result = engine::toRelativePath(path);
        if (isDir && !result.empty() && result.back() != '/' && result.back() != '\\') result += "/";
        return engine::Result::success("", result);
    }

    engine::Result deleteToTrash(const std::string& relPath, const std::string& path,
                                 bool isDir, int limit) {
        std::string trashName;
        std::string errMsg;
        if (!moveToTrash(relPath, path, isDir, trashName, errMsg)) {
            return engine::Result::error("", "delete to trash failed: " + errMsg);
        }
        trimTrashByLimit(limit);
        return engine::Result::success("", "moved to trash: " + trashName);
    }

    bool moveToTrash(const std::string& relPath, const std::string& absSrc, bool isDir,
                     std::string& trashName, std::string& errMsg) {
        (void)relPath;
        std::error_code ec;
        fs::path root(trashRoot());
        fs::create_directories(root, ec);
        if (ec) { errMsg = "create trash dir failed: " + ec.message(); return false; }

        std::string base = fs::path(absSrc).filename().string();
        if (base.empty()) {
            // 处理末尾带斜杠的路径
            std::string trimmed = absSrc;
            while (!trimmed.empty() && (trimmed.back() == '/' || trimmed.back() == '\\')) {
                trimmed.pop_back();
            }
            base = fs::path(trimmed).filename().string();
        }

        std::string suffix = nowSuffix();
        std::string newName = base + "." + suffix;
        for (int i = 2; ; ++i) {
            std::error_code sec;
            if (!fs::exists(root / newName, sec)) break;
            newName = base + "." + suffix + "-" + std::to_string(i);
        }

        fs::path dest = root / newName;

        std::error_code rec;
        fs::rename(absSrc, dest, rec);
        if (rec) {
            // 跨盘时退化为复制 + 删除
            std::error_code cec;
            fs::copy(absSrc, dest, fs::copy_options::recursive | fs::copy_options::overwrite_existing, cec);
            if (cec) { errMsg = "move to trash failed: " + cec.message(); return false; }
            std::error_code dec;
            fs::remove_all(absSrc, dec);
            if (dec) { errMsg = "remove source failed: " + dec.message(); return false; }
        }

        (void)isDir;
        trashName = newName;
        return true;
    }

    engine::Result deleteMultiple(const std::string& paths, int limit) {
        std::istringstream iss(paths);
        std::string line;
        std::vector<std::string> results;

        while (std::getline(iss, line)) {
            line = trimSpace(line);
            if (line.empty()) continue;

            engine::Result r = deleteSingle(line, limit);
            if (r.code == "20") {
                if (r.data.has_value() && r.data.type() == typeid(std::string)) {
                    results.push_back(std::any_cast<std::string>(r.data));
                }
            } else {
                results.push_back(r.text);
            }
        }

        if (results.empty()) return engine::Result::success("", "no paths deleted");
        std::ostringstream joined;
        for (size_t i = 0; i < results.size(); ++i) {
            if (i > 0) joined << "\n";
            joined << results[i];
        }
        return engine::Result::success("", joined.str());
    }
};

static struct DeleteRegistrar {
    DeleteRegistrar() { engine::getDefaultRegister().registerCommand("delete", std::make_shared<DeleteCommand>()); }
} _delete_reg;

} // namespace commands
} // namespace aip