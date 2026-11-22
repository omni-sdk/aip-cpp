#pragma once

#include <string>

namespace aip {
namespace engine {

// 编码统一入口，供 make/read/write/append/insert/replace/pipe/regex 复用。
// 支持：utf-8 / utf8 / utf-16 / utf16 / utf-16le / utf16le /
//       utf-16be / utf16be / gbk / gb2312 / gb18030 / big5
// 未识别的编码返回 false，由调用方返回 40 错误。

// 判断编码名是否受支持（大小写不敏感）。
bool isEncodingSupported(const std::string& encoding);

// 将原始字节按指定编码解码为 UTF-8 字符串。
// encoding 为空时按 utf-8 处理。失败返回 false 并填充 errMsg。
bool decodeToUtf8(const std::string& raw, const std::string& encoding,
                  std::string& out, std::string& errMsg);

// 将 UTF-8 字符串按指定编码编码为字节。
// encoding 为空时按 utf-8 处理。失败返回 false 并填充 errMsg。
bool encodeFromUtf8(const std::string& utf8, const std::string& encoding,
                    std::string& out, std::string& errMsg);

// 规范化编码名：去空白、转小写。
std::string normalizeEncoding(const std::string& encoding);

} // namespace engine
} // namespace aip