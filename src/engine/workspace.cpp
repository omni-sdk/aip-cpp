#include "engine/workspace.h"
#include <filesystem>
#include <algorithm>

namespace aip {
namespace engine {

static std::string g_wsRoot = "./";

void setWorkspaceRoot(const std::string& path) {
    g_wsRoot = path;
    if (!g_wsRoot.empty() && g_wsRoot.back() != '/' && g_wsRoot.back() != '\\')
        g_wsRoot += '/';
}

std::string getWorkspaceRoot() { return g_wsRoot; }

std::string resolvePath(const std::string& relPath) {
    namespace fs = std::filesystem;
    fs::path base(g_wsRoot);
    return (base / relPath).lexically_normal().string();
}

std::string toRelativePath(const std::string& absPath) {
    namespace fs = std::filesystem;
    fs::path target(absPath);
    fs::path root(g_wsRoot);
    fs::path rel = fs::relative(target, root);
    std::string s = rel.string();
    std::replace(s.begin(), s.end(), '\\', '/');
    return s;
}

} // namespace engine
} // namespace aip