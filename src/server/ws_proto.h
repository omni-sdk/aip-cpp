#pragma once
#include <string>

#ifdef _WIN32
    #include <winsock2.h>
#else
    #include <sys/socket.h>
#endif

namespace ws_proto {
    enum OpCode { TEXT = 1, CLOSE = 8, PING = 9, PONG = 10 };
    std::string createFrame(const std::string& payload, OpCode opcode = TEXT);
    bool readFrame(int socket, std::string& payload, OpCode& opcode);
}