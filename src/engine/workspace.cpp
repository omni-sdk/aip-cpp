#include "engine/workspace.h"

#include <algorithm>
#include <filesystem>
#include <system_error>

#include "configure/configure.h"

namespace aip {
namespace engine {

namespace fs = std::filesystem;

namespace {

// workspaceRootAbs 返回 workspace 配置的绝对路径；配置为空时回退 ./workspace。
std::string workspaceRootAbs() {
    std::string ws = configure::getString("workspace");
    if (ws.empty()) ws = "./workspace";
    std::error_code ec;
    fs::path abs = fs::absolute(fs::path(ws), ec);
    if (ec) return fs::path(ws).lexically_normal().string();
    return abs.lexically_normal().string();
}

} // namespace

std::string resolvePath(const std::string& relPath) {
    fs::path p(relPath);
    if (p.is_absolute()) return p.lexically_normal().string();
    fs::path base(workspaceRootAbs());
    return (base / p).lexically_normal().string();
}

std::string resolveWorkdirPath(const std::string& rel) {
    fs::path p(rel);
    p = p.lexically_normal();
    if (p.is_absolute()) return p.string();

    // 优先使用 workspace 配置作为基准目录
    std::string ws = configure::getString("workspace");
    if (!ws.empty()) {
        std::error_code ec;
        fs::path absWs = fs::absolute(fs::path(ws), ec);
        if (!ec) {
            fs::path joined = (absWs.lexically_normal() / p).lexically_normal();
            return joined.string();
        }
    }

    // 回退到进程当前工作目录
    std::error_code ec;
    fs::path cwd = fs::current_path(ec);
    if (ec) cwd = fs::path(".");
    return (cwd / p).lexically_normal().string();
}

std::string workspaceDir() { return workspaceRootAbs(); }

bool ensureWorkspace(std::string& errorMsg) {
    std::error_code ec;
    fs::create_directories(fs::path(workspaceDir()), ec);
    if (ec) {
        errorMsg = ec.message();
        return false;
    }
    return true;
}

std::string toRelativePath(const std::string& absPath) {
    fs::path target(absPath);
    fs::path root(workspaceRootAbs());

    std::error_code ec;
    fs::path rel = fs::relative(target, root, ec);
    if (ec) return absPath;

    std::string s = rel.generic_string();
    // 路径不在工作区内，返回原路径
    if (s == ".." || s.rfind("../", 0) == 0) return absPath;
    if (s == ".") return "./";
    return "./" + s;
}

// 兼容旧接口：仅设置 workspace 配置
void setWorkspaceRoot(const std::string& path) { configure::set("workspace", path); }

std::string getWorkspaceRoot() {
    std::string ws = configure::getString("workspace");
    if (ws.empty()) return "./";
    if (ws.back() != '/' && ws.back() != '\\') ws += '/';
    return ws;
}

} // namespace engine
} // namespace aip