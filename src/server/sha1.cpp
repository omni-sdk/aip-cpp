#include "sha1.h"
#include <cstring>
#include <sstream>
#include <iomanip>

namespace sha1 {

static inline uint32_t rotl32(uint32_t x, unsigned n) {
    return (x << n) | (x >> (32 - n));
}

std::string hash(const std::string& data) {
    // 预处理
    std::string msg = data;
    uint64_t bitlen = msg.size() * 8;
    msg += (char)0x80;
    while ((msg.size() % 64) != 56) msg += (char)0;
    for (int i = 7; i >= 0; --i) msg += (char)((bitlen >> (i * 8)) & 0xFF);

    uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE, h3 = 0x10325476, h4 = 0xC3D2E1F0;

    for (size_t i = 0; i < msg.size(); i += 64) {
        uint32_t w[80];
        const uint8_t* block = (const uint8_t*)&msg[i];
        for (int t = 0; t < 16; ++t) {
            w[t] = (block[t*4] << 24) | (block[t*4+1] << 16) | (block[t*4+2] << 8) | block[t*4+3];
        }
        for (int t = 16; t < 80; ++t) {
            w[t] = rotl32(w[t-3] ^ w[t-8] ^ w[t-14] ^ w[t-16], 1);
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int t = 0; t < 80; ++t) {
            uint32_t f, k;
            if (t < 20) { f = (b & c) | ((~b) & d); k = 0x5A827999; }
            else if (t < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (t < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t temp = rotl32(a, 5) + f + e + k + w[t];
            e = d; d = c; c = rotl32(b, 30); b = a; a = temp;
        }
        h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
    }

    // 输出为十六进制字符串（小写）
    std::ostringstream oss;
    oss << std::hex << std::setfill('0')
        << std::setw(8) << h0
        << std::setw(8) << h1
        << std::setw(8) << h2
        << std::setw(8) << h3
        << std::setw(8) << h4;
    return oss.str();
}

} // namespace sha1