#pragma once

#include <string>

namespace aip {
namespace engine {

// 工作区路径解析
void setWorkspaceRoot(const std::string& path);
std::string getWorkspaceRoot();

// 将相对路径解析为绝对路径
std::string resolvePath(const std::string& relPath);

// 将绝对路径转为相对于工作区的路径
std::string toRelativePath(const std::string& absPath);

} // namespace engine
} // namespace aip