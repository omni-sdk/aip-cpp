#pragma once

#include <string>

namespace lep {
namespace engine {

// 工作区路径解析（与 Go 版 engine/workspace.go 对齐）

// ResolvePath 将相对路径转为基于工作区的绝对路径。
// 用于文件操作：make、read、delete、list 等。
// 绝对路径直接返回。
std::string resolvePath(const std::string& relPath);

// ResolveWorkdirPath 将相对路径转为绝对路径。
// 优先使用 workspace 配置作为基准目录，回退到进程当前工作目录。
// 用于 execute、terminal 等指令的 at 参数解析。
std::string resolveWorkdirPath(const std::string& rel);

// WorkspaceDir 返回当前配置的工作区目录（绝对路径）。
std::string workspaceDir();

// EnsureWorkspace 确保工作区目录存在。
bool ensureWorkspace(std::string& errorMsg);

// ToRelativePath 将绝对路径转为相对于工作区的路径。
// 如果路径不在工作区内，返回原路径（与 Go 版一致，不再输出 ../..）。
std::string toRelativePath(const std::string& absPath);

// 兼容旧接口
void setWorkspaceRoot(const std::string& path);
std::string getWorkspaceRoot();

} // namespace engine
} // namespace lep