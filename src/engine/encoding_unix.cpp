//go:build !windows
// encoding_unix.cpp — 非 Windows 平台的编码占位实现。
// 与 encoding.cpp 的 #ifdef _WIN32 分支互补：此处不做任何事，
// 仅保证构建系统在非 Windows 下也能链接到同名符号（由 encoding.cpp 提供）。
// 当前构建目标为 Windows(MinGW)，本文件为空实现，避免重复定义。

#include "engine/encoding.h"

namespace lep {
namespace engine {

// 全部实现位于 encoding.cpp，非 Windows 分支返回不支持。
// 本文件刻意留空，仅为占位与说明。

} // namespace engine
} // namespace lep