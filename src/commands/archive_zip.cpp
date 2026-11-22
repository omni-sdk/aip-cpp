#include "commands/archive_zip.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace aip {
namespace commands {

namespace fs = std::filesystem;

namespace {

void put16(std::string& out, uint16_t v) {
    out.push_back(static_cast<char>(v & 0xFF));
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
}

void put32(std::string& out, uint32_t v) {
    out.push_back(static_cast<char>(v & 0xFF));
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
    out.push_back(static_cast<char>((v >> 16) & 0xFF));
    out.push_back(static_cast<char>((v >> 24) & 0xFF));
}

uint16_t get16(const std::string& s, size_t off) {
    return static_cast<uint16_t>(
        static_cast<unsigned char>(s[off]) |
        (static_cast<unsigned char>(s[off + 1]) << 8));
}

uint32_t get32(const std::string& s, size_t off) {
    return static_cast<uint32_t>(
        static_cast<unsigned char>(s[off]) |
        (static_cast<unsigned char>(s[off + 1]) << 8) |
        (static_cast<unsigned char>(s[off + 2]) << 16) |
        (static_cast<unsigned char>(s[off + 3]) << 24));
}

bool readAll(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    std::streamoff size = f.tellg();
    f.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(size));
    if (size > 0) f.read(&out[0], size);
    return true;
}

bool writeAll(const std::string& path, const std::string& data) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    return true;
}

// 简易 CRC32
uint32_t crc32(const std::string& data) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        init = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char ch : data) {
        c = table[(c ^ ch) & 0xFF] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFu;
}

std::string toSlash(std::string s) {
    for (auto& c : s) if (c == '\\') c = '/';
    return s;
}

} // namespace

bool zipCreate(const std::string& srcAbs, const std::string& dstAbs, std::string& errMsg) {
    std::error_code ec;
    if (!fs::exists(srcAbs, ec)) { errMsg = "source not found"; return false; }

    std::vector<std::pair<std::string, std::string>> entries; // (name, absPath)
    fs::path srcPath(srcAbs);

    if (fs::is_regular_file(srcPath, ec)) {
        entries.emplace_back(srcPath.filename().string(), srcPath.string());
    } else if (fs::is_directory(srcPath, ec)) {
        for (auto it = fs::recursive_directory_iterator(srcPath, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            const auto& entry = *it;
            std::error_code fec;
            std::string rel = fs::relative(entry.path(), srcPath.parent_path(), fec).generic_string();
            if (fec) continue;
            if (entry.is_directory(fec)) {
                entries.emplace_back(rel + "/", "");
            } else if (entry.is_regular_file(fec)) {
                entries.emplace_back(rel, entry.path().string());
            }
        }
    } else {
        errMsg = "unsupported source type";
        return false;
    }

    std::string out;
    std::vector<uint32_t> centralOffsets;

    for (const auto& kv : entries) {
        const std::string& name = kv.first;
        bool isDir = name.size() > 0 && name.back() == '/';

        std::string data;
        if (!isDir) {
            if (!readAll(kv.second, data)) { errMsg = "read file failed: " + kv.second; return false; }
        }

        uint32_t crc = isDir ? 0 : crc32(data);
        uint32_t size = static_cast<uint32_t>(data.size());
        uint32_t offset = static_cast<uint32_t>(out.size());

        // local file header
        put32(out, 0x04034b50);
        put16(out, 20);          // version needed
        put16(out, 0x0800);      // flags: UTF-8
        put16(out, 0);           // method: store
        put16(out, 0);           // mod time
        put16(out, 0);           // mod date
        put32(out, crc);
        put32(out, size);        // compressed
        put32(out, size);        // uncompressed
        put16(out, static_cast<uint16_t>(name.size()));
        put16(out, 0);           // extra len
        out += name;
        if (!isDir) out += data;

        centralOffsets.push_back(offset);
    }

    uint32_t centralStart = static_cast<uint32_t>(out.size());

    for (size_t i = 0; i < entries.size(); ++i) {
        const std::string& name = entries[i].first;
        bool isDir = name.size() > 0 && name.back() == '/';

        std::string data;
        if (!isDir) {
            if (!readAll(entries[i].second, data)) { errMsg = "read file failed"; return false; }
        }
        uint32_t crc = isDir ? 0 : crc32(data);
        uint32_t size = static_cast<uint32_t>(data.size());

        put32(out, 0x02014b50);
        put16(out, 20);          // version made by
        put16(out, 20);          // version needed
        put16(out, 0x0800);      // flags
        put16(out, 0);           // method
        put16(out, 0);
        put16(out, 0);
        put32(out, crc);
        put32(out, size);
        put32(out, size);
        put16(out, static_cast<uint16_t>(name.size()));
        put16(out, 0);           // extra
        put16(out, 0);           // comment
        put16(out, 0);           // disk start
        put16(out, 0);           // internal attr
        put32(out, isDir ? 0x10 : 0); // external attr
        put32(out, centralOffsets[i]);
        out += name;
    }

    uint32_t centralSize = static_cast<uint32_t>(out.size()) - centralStart;

    // end of central directory
    put32(out, 0x06054b50);
    put16(out, 0);
    put16(out, 0);
    put16(out, static_cast<uint16_t>(entries.size()));
    put16(out, static_cast<uint16_t>(entries.size()));
    put32(out, centralSize);
    put32(out, centralStart);
    put16(out, 0);

    std::error_code pec;
    fs::create_directories(fs::path(dstAbs).parent_path(), pec);
    if (!writeAll(dstAbs, out)) { errMsg = "write zip failed"; return false; }
    return true;
}

bool zipExtract(const std::string& srcAbs, const std::string& dstAbs, std::string& errMsg) {
    std::string buf;
    if (!readAll(srcAbs, buf)) { errMsg = "read zip failed"; return false; }
    if (buf.size() < 22) { errMsg = "invalid zip: too small"; return false; }

    // 从尾部查找 EOCD
    size_t eocd = std::string::npos;
    size_t searchStart = buf.size() > 65557 ? buf.size() - 65557 : 0;
    for (size_t i = buf.size() - 22 + 1; i-- > searchStart;) {
        if (get32(buf, i) == 0x06054b50) { eocd = i; break; }
    }
    if (eocd == std::string::npos) { errMsg = "invalid zip: EOCD not found"; return false; }

    uint16_t entryCount = get16(buf, eocd + 10);
    uint32_t centralOffset = get32(buf, eocd + 16);

    size_t pos = centralOffset;
    for (uint16_t i = 0; i < entryCount; ++i) {
        if (pos + 46 > buf.size()) { errMsg = "invalid zip: central dir truncated"; return false; }
        if (get32(buf, pos) != 0x02014b50) { errMsg = "invalid zip: bad central header"; return false; }

        uint16_t method = get16(buf, pos + 10);
        uint32_t compSize = get32(buf, pos + 20);
        uint16_t nameLen = get16(buf, pos + 28);
        uint16_t extraLen = get16(buf, pos + 30);
        uint16_t commentLen = get16(buf, pos + 32);
        uint32_t localOffset = get32(buf, pos + 42);

        if (pos + 46 + nameLen > buf.size()) { errMsg = "invalid zip: name truncated"; return false; }
        std::string name = buf.substr(pos + 46, nameLen);
        pos += 46 + nameLen + extraLen + commentLen;

        if (localOffset + 30 > buf.size()) { errMsg = "invalid zip: local header truncated"; return false; }
        if (get32(buf, localOffset) != 0x04034b50) { errMsg = "invalid zip: bad local header"; return false; }
        uint16_t localNameLen = get16(buf, localOffset + 26);
        uint16_t localExtraLen = get16(buf, localOffset + 28);
        size_t dataStart = localOffset + 30 + localNameLen + localExtraLen;
        if (dataStart + compSize > buf.size()) { errMsg = "invalid zip: data truncated"; return false; }

        std::string data = buf.substr(dataStart, compSize);

        if (method != 0) {
            errMsg = "unsupported zip method " + std::to_string(method) +
                     " (only store supported, file: " + name + ")";
            return false;
        }

        bool isDir = !name.empty() && name.back() == '/';
        fs::path target = fs::path(dstAbs) / name;

        std::error_code ec;
        if (isDir) {
            fs::create_directories(target, ec);
            continue;
        }
        fs::create_directories(target.parent_path(), ec);
        if (!writeAll(target.string(), data)) {
            errMsg = "write file failed: " + target.string();
            return false;
        }
    }

    return true;
}

} // namespace commands
} // namespace aip