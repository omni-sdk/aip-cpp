#pragma once

#include <string>

namespace lep {
namespace commands {

// 以未压缩 TAR 格式打包 src（文件或目录）到 dst。
bool tarCreate(const std::string& srcAbs, const std::string& dstAbs, std::string& errMsg);

// 解压 TAR 到 dst 目录。
bool tarExtract(const std::string& srcAbs, const std::string& dstAbs, std::string& errMsg);

} // namespace commands
} // namespace lep