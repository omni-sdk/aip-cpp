#include "ws_proto.h"
#include <cstring>

namespace ws_proto {

std::string createFrame(const std::string& payload, OpCode opcode) {
    std::string f;
    f += (char)(0x80 | opcode);
    size_t n = payload.size();
    if (n <= 125) {
        f += (char)n;
    } else if (n <= 65535) {
        f += (char)126;
        f += (char)((n >> 8) & 0xFF);
        f += (char)(n & 0xFF);
    } else {
        f += (char)127;
        for (int i = 7; i >= 0; i--) f += (char)((n >> (i * 8)) & 0xFF);
    }
    f += payload;
    return f;
}

bool readFrame(int socket, std::string& payload, OpCode& opcode) {
    unsigned char h[2];
    if (recv(socket, (char*)h, 2, 0) != 2) return false;
    opcode = (OpCode)(h[0] & 0xF);
    bool masked = (h[1] & 0x80) != 0;
    size_t n = h[1] & 0x7F;
    if (n == 126) {
        unsigned char e[2];
        if (recv(socket, (char*)e, 2, 0) != 2) return false;
        n = (e[0] << 8) | e[1];
    } else if (n == 127) {
        unsigned char e[8];
        if (recv(socket, (char*)e, 8, 0) != 8) return false;
        n = 0;
        for (int i = 0; i < 8; i++) n = (n << 8) | e[i];
    }
    char mk[4] = {0};
    if (masked && recv(socket, mk, 4, 0) != 4) return false;
    payload.resize(n);
    size_t r = 0;
    while (r < n) {
        int rr = recv(socket, &payload[r], (int)(n - r), 0);
        if (rr <= 0) return false;
        r += rr;
    }
    if (masked) for (size_t i = 0; i < n; i++) payload[i] ^= mk[i % 4];
    return true;
}

} // namespace ws_proto