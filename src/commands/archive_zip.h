#pragma once

#include <string>

namespace lep {
namespace commands {

// 以 store（不压缩）模式将 src 写入 zip 包。src 可为文件或目录。
bool zipCreate(const std::string& srcAbs, const std::string& dstAbs, std::string& errMsg);

// 解压 zip 到 dst 目录。支持 store 与 deflate 两种方法（deflate 需 zlib）。
bool zipExtract(const std::string& srcAbs, const std::string& dstAbs, std::string& errMsg);

} // namespace commands
} // namespace lep