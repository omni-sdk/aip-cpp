#include <iostream>
#include "sha1.h"
#include "base64.h"

int main() {
    std::string key = "dGhlIHNhbXBsZSBub25jZQ==";
    std::string magic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    std::string sha1Hex = sha1::hash(key + magic);
    std::cout << "SHA1: " << sha1Hex << std::endl;
    std::string sha1Bin;
    for (size_t i = 0; i < sha1Hex.length(); i += 2) {
        sha1Bin += (char)strtol(sha1Hex.substr(i, 2).c_str(), nullptr, 16);
    }
    std::string accept = base64::encode(sha1Bin);
    std::cout << "Accept: " << accept << std::endl;
    std::cout << (accept == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=" ? "PASS" : "FAIL") << std::endl;
    return 0;
}