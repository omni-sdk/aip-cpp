#include "engine/encoding.h"

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#endif

namespace lep {
namespace engine {

namespace {

std::string trim(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

#ifdef _WIN32

// 编码名 → Windows 代码页
bool codePageOf(const std::string& enc, UINT& cp) {
    if (enc == "utf-8" || enc == "utf8") { cp = CP_UTF8; return true; }
    if (enc == "gbk" || enc == "gb2312") { cp = 936; return true; }
    if (enc == "gb18030") { cp = 54936; return true; }
    if (enc == "big5") { cp = 950; return true; }
    if (enc == "utf-16" || enc == "utf16" || enc == "utf-16le" || enc == "utf16le") {
        cp = 1200; return true;
    }
    if (enc == "utf-16be" || enc == "utf16be") { cp = 1201; return true; }
    return false;
}

bool isUtf16Le(const std::string& enc) {
    return enc == "utf-16" || enc == "utf16" || enc == "utf-16le" || enc == "utf16le";
}

bool isUtf16Be(const std::string& enc) {
    return enc == "utf-16be" || enc == "utf16be";
}

bool wideToMulti(const std::wstring& w, UINT cp, std::string& out) {
    if (w.empty()) { out.clear(); return true; }
    int need = WideCharToMultiByte(cp, 0, w.data(), static_cast<int>(w.size()),
                                   nullptr, 0, nullptr, nullptr);
    if (need <= 0) return false;
    out.resize(static_cast<size_t>(need));
    int got = WideCharToMultiByte(cp, 0, w.data(), static_cast<int>(w.size()),
                                  &out[0], need, nullptr, nullptr);
    if (got <= 0) return false;
    out.resize(static_cast<size_t>(got));
    return true;
}

bool multiToWide(const std::string& s, UINT cp, std::wstring& out) {
    if (s.empty()) { out.clear(); return true; }
    int need = MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (need <= 0) return false;
    out.resize(static_cast<size_t>(need));
    int got = MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()),
                                  &out[0], need);
    if (got <= 0) return false;
    out.resize(static_cast<size_t>(got));
    return true;
}

#endif // _WIN32

} // namespace

std::string normalizeEncoding(const std::string& encoding) {
    std::string s = trim(encoding);
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool isEncodingSupported(const std::string& encoding) {
    std::string enc = normalizeEncoding(encoding);
    if (enc.empty()) return true;
#ifdef _WIN32
    UINT cp = 0;
    return codePageOf(enc, cp);
#else
    return enc == "utf-8" || enc == "utf8";
#endif
}

bool decodeToUtf8(const std::string& raw, const std::string& encoding,
                  std::string& out, std::string& errMsg) {
    std::string enc = normalizeEncoding(encoding);
    if (enc.empty()) enc = "utf-8";

    if (enc == "utf-8" || enc == "utf8") { out = raw; return true; }

#ifdef _WIN32
    UINT cp = 0;
    if (!codePageOf(enc, cp)) {
        errMsg = "unsupported encoding: " + enc;
        return false;
    }

    // UTF-16：先按宽字符读入，再转 UTF-8
    if (isUtf16Le(enc) || isUtf16Be(enc)) {
        if (raw.empty()) { out.clear(); return true; }
        // 去掉可能的 BOM
        std::string body = raw;
        if (body.size() >= 2) {
            unsigned char b0 = static_cast<unsigned char>(body[0]);
            unsigned char b1 = static_cast<unsigned char>(body[1]);
            if ((b0 == 0xFF && b1 == 0xFE) || (b0 == 0xFE && b1 == 0xFF)) {
                body = body.substr(2);
            }
        }
        if (body.size() % 2 != 0) {
            errMsg = "invalid utf-16 content: odd byte length";
            return false;
        }
        std::wstring w;
        w.resize(body.size() / 2);
        std::memcpy(&w[0], body.data(), body.size());
        if (isUtf16Be(enc)) {
            for (auto& ch : w) {
                unsigned short v = static_cast<unsigned short>(ch);
                v = static_cast<unsigned short>((v >> 8) | (v << 8));
                ch = static_cast<wchar_t>(v);
            }
        }
        return wideToMulti(w, CP_UTF8, out);
    }

    std::wstring w;
    if (!multiToWide(raw, cp, w)) {
        errMsg = "decode failed for encoding: " + enc;
        return false;
    }
    if (!wideToMulti(w, CP_UTF8, out)) {
        errMsg = "convert to utf-8 failed for encoding: " + enc;
        return false;
    }
    return true;
#else
    errMsg = "unsupported encoding on this platform: " + enc;
    return false;
#endif
}

bool encodeFromUtf8(const std::string& utf8, const std::string& encoding,
                    std::string& out, std::string& errMsg) {
    std::string enc = normalizeEncoding(encoding);
    if (enc.empty()) enc = "utf-8";

    if (enc == "utf-8" || enc == "utf8") { out = utf8; return true; }

#ifdef _WIN32
    UINT cp = 0;
    if (!codePageOf(enc, cp)) {
        errMsg = "unsupported encoding: " + enc;
        return false;
    }

    std::wstring w;
    if (!multiToWide(utf8, CP_UTF8, w)) {
        errMsg = "convert from utf-8 failed";
        return false;
    }

    if (isUtf16Le(enc) || isUtf16Be(enc)) {
        std::wstring body = w;
        if (isUtf16Be(enc)) {
            for (auto& ch : body) {
                unsigned short v = static_cast<unsigned short>(ch);
                v = static_cast<unsigned short>((v >> 8) | (v << 8));
                ch = static_cast<wchar_t>(v);
            }
        }
        std::string bytes(body.size() * sizeof(wchar_t), '\0');
        if (!body.empty()) std::memcpy(&bytes[0], body.data(), bytes.size());
        // 使用 BOM 与 Go 版 UseBOM 行为一致
        std::string bom;
        if (isUtf16Le(enc)) bom = std::string("\xFF\xFE", 2);
        else bom = std::string("\xFE\xFF", 2);
        out = bom + bytes;
        return true;
    }

    if (!wideToMulti(w, cp, out)) {
        errMsg = "encode failed for encoding: " + enc;
        return false;
    }
    return true;
#else
    errMsg = "unsupported encoding on this platform: " + enc;
    return false;
#endif
}

} // namespace engine
} // namespace lep