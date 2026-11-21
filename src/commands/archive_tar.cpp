#include "commands/archive_tar.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace lep {
namespace commands {

namespace fs = std::filesystem;

namespace {

constexpr size_t kBlock = 512;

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

void setOctal(char* field, size_t fieldLen, unsigned long long value) {
    // tar 使用八进制，尾部 \0
    std::string s;
    if (value == 0) s = "0";
    while (value > 0) {
        s.insert(s.begin(), static_cast<char>('0' + (value & 7)));
        value >>= 3;
    }
    if (s.size() >= fieldLen) s = s.substr(s.size() - (fieldLen - 1));
    std::memset(field, '0', fieldLen - 1);
    field[fieldLen - 1] = '\0';
    std::memcpy(field + (fieldLen - 1 - s.size()), s.data(), s.size());
}

unsigned long long parseOctal(const char* field, size_t fieldLen) {
    unsigned long long v = 0;
    for (size_t i = 0; i < fieldLen; ++i) {
        char c = field[i];
        if (c == '\0' || c == ' ') break;
        if (c < '0' || c > '7') continue;
        v = v * 8 + static_cast<unsigned long long>(c - '0');
    }
    return v;
}

void buildHeader(char* h, const std::string& name, uint64_t size, char type) {
    std::memset(h, 0, kBlock);
    std::string n = name;
    if (n.size() > 100) n = n.substr(0, 100);
    std::memcpy(h, n.data(), n.size());
    setOctal(h + 100, 8, 0644);
    setOctal(h + 108, 8, 0);
    setOctal(h + 116, 8, 0);
    setOctal(h + 124, 12, size);
    setOctal(h + 136, 12, 0);
    h[156] = type;
    std::memset(h + 257, ' ', 8);
    std::memcpy(h + 257, "ustar", 5);
    std::memcpy(h + 263, "00", 2);

    // checksum
    unsigned long sum = 0;
    for (size_t i = 0; i < kBlock; ++i) sum += static_cast<unsigned char>(h[i]);
    char cks[8];
    std::snprintf(cks, sizeof(cks), "%06lo", sum);
    std::memcpy(h + 148, cks, 6);
    h[154] = ' ';
    h[155] = '\0';
}

std::string padTo512(const std::string& data) {
    std::string out = data;
    size_t rem = out.size() % kBlock;
    if (rem != 0) out.append(kBlock - rem, '\0');
    return out;
}

} // namespace

bool tarCreate(const std::string& srcAbs, const std::string& dstAbs, std::string& errMsg) {
    std::error_code ec;
    if (!fs::exists(srcAbs, ec)) { errMsg = "source not found"; return false; }

    std::string out;
    fs::path srcPath(srcAbs);

    std::vector<std::pair<std::string, std::string>> entries;
    if (fs::is_regular_file(srcPath, ec)) {
        entries.emplace_back(srcPath.filename().string(), srcPath.string());
    } else if (fs::is_directory(srcPath, ec)) {
        for (auto it = fs::recursive_directory_iterator(srcPath, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            const auto& entry = *it;
            std::error_code fec;
            std::string rel = fs::relative(entry.path(), srcPath.parent_path(), fec).generic_string();
            if (fec) continue;
            if (entry.is_directory(fec)) entries.emplace_back(rel + "/", "");
            else if (entry.is_regular_file(fec)) entries.emplace_back(rel, entry.path().string());
        }
    } else {
        errMsg = "unsupported source type";
        return false;
    }

    for (const auto& kv : entries) {
        bool isDir = !kv.first.empty() && kv.first.back() == '/';
        std::string data;
        if (!isDir) {
            if (!readAll(kv.second, data)) { errMsg = "read file failed: " + kv.second; return false; }
        }

        char header[kBlock];
        buildHeader(header, kv.first, static_cast<uint64_t>(data.size()), isDir ? '5' : '0');
        out.append(header, kBlock);
        if (!isDir) out += padTo512(data);
    }

    out.append(2 * kBlock, '\0');

    std::error_code pec;
    fs::create_directories(fs::path(dstAbs).parent_path(), pec);
    if (!writeAll(dstAbs, out)) { errMsg = "write tar failed"; return false; }
    return true;
}

bool tarExtract(const std::string& srcAbs, const std::string& dstAbs, std::string& errMsg) {
    std::string buf;
    if (!readAll(srcAbs, buf)) { errMsg = "read tar failed"; return false; }

    size_t pos = 0;
    while (pos + kBlock <= buf.size()) {
        const char* h = buf.data() + pos;
        bool allZero = true;
        for (size_t i = 0; i < kBlock; ++i) {
            if (h[i] != 0) { allZero = false; break; }
        }
        if (allZero) break;

        std::string name(h, strnlen(h, 100));
        if (name.empty()) break;

        uint64_t size = parseOctal(h + 124, 12);
        char type = h[156];
        pos += kBlock;

        fs::path target = fs::path(dstAbs) / name;

        if (type == '5') {
            std::error_code ec;
            fs::create_directories(target, ec);
            continue;
        }

        if (pos + size > buf.size()) { errMsg = "invalid tar: data truncated"; return false; }
        std::string data = buf.substr(pos, static_cast<size_t>(size));

        std::error_code ec;
        fs::create_directories(target.parent_path(), ec);
        if (!writeAll(target.string(), data)) {
            errMsg = "write file failed: " + target.string();
            return false;
        }

        pos += static_cast<size_t>(size);
        size_t rem = pos % kBlock;
        if (rem != 0) pos += kBlock - rem;
    }

    return true;
}

} // namespace commands
} // namespace lep