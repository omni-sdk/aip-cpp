#include "commands/ftp_client.h"

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
using socklen_type = int;
#define CLOSE_SOCK closesocket
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using socklen_type = socklen_t;
#define CLOSE_SOCK close
#endif

namespace lep {
namespace commands {

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
struct WinsockInit {
    WinsockInit() {
        WSADATA wd;
        WSAStartup(MAKEWORD(2, 2), &wd);
    }
    ~WinsockInit() { WSACleanup(); }
};
WinsockInit g_winsockInit;
#endif

std::string trimCRLF(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

bool readAllFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream oss;
    oss << f.rdbuf();
    out = oss.str();
    return true;
}

bool writeAllFile(const std::string& path, const std::string& data) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
    return true;
}

} // namespace

FtpClient::FtpClient() = default;

FtpClient::~FtpClient() { quit(); }

bool FtpClient::readLine(std::string& line, std::string& errMsg) {
    line.clear();
    char c = 0;
    while (true) {
        int n = static_cast<int>(recv(sock_, &c, 1, 0));
        if (n <= 0) {
            errMsg = "control connection closed";
            return false;
        }
        line.push_back(c);
        if (c == '\n') break;
    }
    line = trimCRLF(line);
    return true;
}

bool FtpClient::readReply(int& code, std::string& text, std::string& errMsg) {
    std::string line;
    if (!readLine(line, errMsg)) return false;
    if (line.size() < 3) {
        errMsg = "invalid ftp reply: " + line;
        return false;
    }

    code = std::stoi(line.substr(0, 3));
    text = line;

    // 多行回复：3 位码后跟 '-'，直到出现相同 3 位码 + 空格
    if (line.size() > 3 && line[3] == '-') {
        std::string prefix = line.substr(0, 3) + " ";
        while (true) {
            std::string more;
            if (!readLine(more, errMsg)) return false;
            text += "\n" + more;
            if (more.compare(0, prefix.size(), prefix) == 0) break;
        }
    }
    return true;
}

bool FtpClient::sendCmd(const std::string& cmd, std::string& errMsg) {
    std::string line = cmd + "\r\n";
    size_t sent = 0;
    while (sent < line.size()) {
        int n = static_cast<int>(send(sock_, line.data() + sent,
                                      static_cast<int>(line.size() - sent), 0));
        if (n <= 0) {
            errMsg = "send command failed";
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

bool FtpClient::expectCode(int want, std::string& errMsg) {
    int code = 0;
    std::string text;
    if (!readReply(code, text, errMsg)) return false;
    if (code != want) {
        errMsg = "unexpected ftp reply: " + text;
        return false;
    }
    return true;
}

bool FtpClient::connect(const std::string& host, int port, std::string& errMsg) {
#ifdef _WIN32
    static bool wsaReady = false;
    if (!wsaReady) {
        WSADATA wd;
        int rc = WSAStartup(MAKEWORD(2, 2), &wd);
        if (rc != 0) {
            errMsg = "WSAStartup failed: " + std::to_string(rc);
            return false;
        }
        wsaReady = true;
    }
#endif

    struct addrinfo hints {};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo* res = nullptr;
    std::string portStr = std::to_string(port);
    int rc = getaddrinfo(host.c_str(), portStr.c_str(), &hints, &res);
    if (rc != 0 || res == nullptr) {
        errMsg = "resolve host failed: " + host;
        return false;
    }

    int s = -1;
    int lastErr = 0;
    for (struct addrinfo* p = res; p != nullptr; p = p->ai_next) {
        s = static_cast<int>(socket(p->ai_family, p->ai_socktype, p->ai_protocol));
        if (s < 0) {
#ifdef _WIN32
            lastErr = WSAGetLastError();
#else
            lastErr = errno;
#endif
            continue;
        }
        if (::connect(s, p->ai_addr, static_cast<socklen_type>(p->ai_addrlen)) == 0) {
            break;
        }
#ifdef _WIN32
        lastErr = WSAGetLastError();
#else
        lastErr = errno;
#endif
        CLOSE_SOCK(s);
        s = -1;
    }
    freeaddrinfo(res);

    if (s < 0) {
        errMsg = "connect failed: " + host + ":" + portStr +
                 " (errno=" + std::to_string(lastErr) + ")";
        return false;
    }

    sock_ = s;
    return expectCode(220, errMsg);
}

bool FtpClient::login(const std::string& user, const std::string& pass, std::string& errMsg) {
    if (!isOpen()) { errMsg = "not connected"; return false; }

    std::string u = user.empty() ? "anonymous" : user;
    std::string p = pass.empty() ? "anonymous" : pass;

    if (!sendCmd("USER " + u, errMsg)) return false;
    int code = 0;
    std::string text;
    if (!readReply(code, text, errMsg)) return false;
    if (code == 230) return true;          // 无需密码
    if (code != 331) {
        errMsg = "USER failed: " + text;
        return false;
    }

    if (!sendCmd("PASS " + p, errMsg)) return false;
    if (!readReply(code, text, errMsg)) return false;
    if (code != 230 && code != 202) {
        errMsg = "PASS failed: " + text;
        return false;
    }
    return true;
}

void FtpClient::quit() {
    if (sock_ == -1) return;
    std::string errMsg;
    sendCmd("QUIT", errMsg);
    CLOSE_SOCK(sock_);
    sock_ = -1;
}

bool FtpClient::pwd(std::string& out, std::string& errMsg) {
    if (!sendCmd("PWD", errMsg)) return false;
    int code = 0;
    std::string text;
    if (!readReply(code, text, errMsg)) return false;
    if (code != 257) { errMsg = "PWD failed: " + text; return false; }

    // 257 "/path" is current directory
    size_t first = text.find('"');
    size_t last = text.rfind('"');
    if (first == std::string::npos || last == std::string::npos || last <= first) {
        out = "/";
        return true;
    }
    out = text.substr(first + 1, last - first - 1);
    return true;
}

bool FtpClient::cwd(const std::string& dir, std::string& errMsg) {
    if (!sendCmd("CWD " + dir, errMsg)) return false;
    return expectCode(250, errMsg);
}

bool FtpClient::cdup(std::string& errMsg) {
    if (!sendCmd("CDUP", errMsg)) return false;
    int code = 0;
    std::string text;
    if (!readReply(code, text, errMsg)) return false;
    if (code != 250 && code != 200) {
        errMsg = "CDUP failed: " + text;
        return false;
    }
    return true;
}

bool FtpClient::pasv(int& port, std::string& errMsg) {
    if (!sendCmd("PASV", errMsg)) return false;
    int code = 0;
    std::string text;
    if (!readReply(code, text, errMsg)) return false;
    if (code != 227) {
        errMsg = "PASV failed: " + text;
        return false;
    }

    size_t lp = text.find('(');
    size_t rp = text.find(')', lp == std::string::npos ? 0 : lp);
    if (lp == std::string::npos || rp == std::string::npos) {
        errMsg = "PASV reply parse failed: " + text;
        return false;
    }

    std::string inside = text.substr(lp + 1, rp - lp - 1);
    std::vector<int> nums;
    std::stringstream ss(inside);
    std::string item;
    while (std::getline(ss, item, ',')) {
        try { nums.push_back(std::stoi(item)); } catch (...) { return false; }
    }
    if (nums.size() != 6) {
        errMsg = "PASV reply invalid: " + text;
        return false;
    }

    port = nums[4] * 256 + nums[5];
    if (port <= 0) {
        errMsg = "PASV returned invalid port";
        return false;
    }
    return true;
}

bool FtpClient::openData(int dataPort, int& dataSock, std::string& errMsg) {
    // 数据连接复用控制连接的目标地址
    struct sockaddr_storage addr {};
    socklen_type addrLen = sizeof(addr);
    if (getpeername(sock_, reinterpret_cast<struct sockaddr*>(&addr), &addrLen) != 0) {
        errMsg = "getpeername failed";
        return false;
    }

    int s = static_cast<int>(socket(addr.ss_family, SOCK_STREAM, 0));
    if (s < 0) {
        errMsg = "create data socket failed";
        return false;
    }

    if (addr.ss_family == AF_INET) {
        auto* in = reinterpret_cast<struct sockaddr_in*>(&addr);
        in->sin_port = htons(static_cast<unsigned short>(dataPort));
    } else if (addr.ss_family == AF_INET6) {
        auto* in6 = reinterpret_cast<struct sockaddr_in6*>(&addr);
        in6->sin6_port = htons(static_cast<unsigned short>(dataPort));
    } else {
        CLOSE_SOCK(s);
        errMsg = "unsupported address family";
        return false;
    }

    if (::connect(s, reinterpret_cast<struct sockaddr*>(&addr), addrLen) != 0) {
        CLOSE_SOCK(s);
        errMsg = "connect data channel failed";
        return false;
    }

    dataSock = s;
    return true;
}

bool FtpClient::setBinary(std::string& errMsg) {
    if (!sendCmd("TYPE I", errMsg)) return false;
    return expectCode(200, errMsg);
}

bool FtpClient::recvAll(int dataSock, std::string& out, std::string& errMsg) {
    out.clear();
    char buf[8192];
    while (true) {
        int n = static_cast<int>(recv(dataSock, buf, sizeof(buf), 0));
        if (n < 0) {
            errMsg = "recv data failed";
            return false;
        }
        if (n == 0) break;
        out.append(buf, static_cast<size_t>(n));
    }
    return true;
}

bool FtpClient::sendAll(int dataSock, const std::string& data, std::string& errMsg) {
    size_t sent = 0;
    while (sent < data.size()) {
        int n = static_cast<int>(send(dataSock, data.data() + sent,
                                      static_cast<int>(data.size() - sent), 0));
        if (n <= 0) {
            errMsg = "send data failed";
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

bool FtpClient::list(std::vector<FtpEntry>& out, std::string& errMsg) {
    int dataPort = 0;
    if (!pasv(dataPort, errMsg)) return false;

    int dataSock = -1;
    if (!openData(dataPort, dataSock, errMsg)) return false;

    if (!sendCmd("LIST", errMsg)) { CLOSE_SOCK(dataSock); return false; }

    int code = 0;
    std::string text;
    if (!readReply(code, text, errMsg)) { CLOSE_SOCK(dataSock); return false; }
    if (code != 150 && code != 125) {
        CLOSE_SOCK(dataSock);
        errMsg = "LIST rejected: " + text;
        return false;
    }

    std::string payload;
    bool recvOk = recvAll(dataSock, payload, errMsg);
    CLOSE_SOCK(dataSock);
    if (!recvOk) return false;

    if (!expectCode(226, errMsg) && !expectCode(250, errMsg)) {
        // 部分服务端可能返回 250
    }

    out.clear();
    std::istringstream iss(payload);
    std::string line;
    while (std::getline(iss, line)) {
        line = trimCRLF(line);
        if (line.empty()) continue;

        FtpEntry entry;
        entry.type = (line[0] == 'd') ? "d" : "-";

        // 解析 size：位于权限串之后
        std::istringstream ls(line);
        std::string perm, links, owner, group, sizeStr;
        ls >> perm >> links >> owner >> group >> sizeStr;
        if (!sizeStr.empty()) {
            try { entry.size = std::stoull(sizeStr); } catch (...) { entry.size = 0; }
        }

        // 文件名：从第 5 个字段之后开始（日期时间之后）
        size_t pos = 0;
        int fields = 0;
        while (pos < line.size() && fields < 8) {
            while (pos < line.size() && line[pos] == ' ') ++pos;
            while (pos < line.size() && line[pos] != ' ') ++pos;
            ++fields;
        }
        while (pos < line.size() && line[pos] == ' ') ++pos;
        entry.name = line.substr(pos);

        if (entry.name.empty()) continue;
        out.push_back(entry);
    }

    return true;
}

bool FtpClient::nlst(std::vector<std::string>& out, std::string& errMsg) {
    int dataPort = 0;
    if (!pasv(dataPort, errMsg)) return false;

    int dataSock = -1;
    if (!openData(dataPort, dataSock, errMsg)) return false;

    if (!sendCmd("NLST", errMsg)) { CLOSE_SOCK(dataSock); return false; }

    int code = 0;
    std::string text;
    if (!readReply(code, text, errMsg)) { CLOSE_SOCK(dataSock); return false; }
    if (code != 150 && code != 125) {
        CLOSE_SOCK(dataSock);
        errMsg = "NLST rejected: " + text;
        return false;
    }

    std::string payload;
    bool recvOk = recvAll(dataSock, payload, errMsg);
    CLOSE_SOCK(dataSock);
    if (!recvOk) return false;

    int doneCode = 0;
    std::string doneText;
    if (!readReply(doneCode, doneText, errMsg)) return false;
    if (doneCode != 226 && doneCode != 250) {
        errMsg = "NLST incomplete: " + doneText;
        return false;
    }

    out.clear();
    std::istringstream iss(payload);
    std::string line;
    while (std::getline(iss, line)) {
        line = trimCRLF(line);
        if (!line.empty()) out.push_back(line);
    }
    return true;
}

bool FtpClient::retr(const std::string& remote, const std::string& localAbs, std::string& errMsg) {
    if (!setBinary(errMsg)) return false;

    int dataPort = 0;
    if (!pasv(dataPort, errMsg)) return false;

    int dataSock = -1;
    if (!openData(dataPort, dataSock, errMsg)) return false;

    if (!sendCmd("RETR " + remote, errMsg)) { CLOSE_SOCK(dataSock); return false; }

    int code = 0;
    std::string text;
    if (!readReply(code, text, errMsg)) { CLOSE_SOCK(dataSock); return false; }
    if (code != 150 && code != 125) {
        CLOSE_SOCK(dataSock);
        errMsg = "RETR rejected: " + text;
        return false;
    }

    std::string payload;
    bool recvOk = recvAll(dataSock, payload, errMsg);
    CLOSE_SOCK(dataSock);
    if (!recvOk) return false;

    int doneCode = 0;
    std::string doneText;
    if (!readReply(doneCode, doneText, errMsg)) return false;
    if (doneCode != 226 && doneCode != 250) {
        errMsg = "RETR incomplete: " + doneText;
        return false;
    }

    std::error_code ec;
    fs::create_directories(fs::path(localAbs).parent_path(), ec);
    if (!writeAllFile(localAbs, payload)) {
        errMsg = "write local file failed: " + localAbs;
        return false;
    }
    return true;
}

bool FtpClient::stor(const std::string& localAbs, const std::string& remote, std::string& errMsg) {
    std::string payload;
    if (!readAllFile(localAbs, payload)) {
        errMsg = "read local file failed: " + localAbs;
        return false;
    }

    if (!setBinary(errMsg)) return false;

    int dataPort = 0;
    if (!pasv(dataPort, errMsg)) return false;

    int dataSock = -1;
    if (!openData(dataPort, dataSock, errMsg)) return false;

    if (!sendCmd("STOR " + remote, errMsg)) { CLOSE_SOCK(dataSock); return false; }

    int code = 0;
    std::string text;
    if (!readReply(code, text, errMsg)) { CLOSE_SOCK(dataSock); return false; }
    if (code != 150 && code != 125) {
        CLOSE_SOCK(dataSock);
        errMsg = "STOR rejected: " + text;
        return false;
    }

    bool sendOk = sendAll(dataSock, payload, errMsg);
    CLOSE_SOCK(dataSock);
    if (!sendOk) return false;

    int doneCode = 0;
    std::string doneText;
    if (!readReply(doneCode, doneText, errMsg)) return false;
    if (doneCode != 226 && doneCode != 250) {
        errMsg = "STOR incomplete: " + doneText;
        return false;
    }
    return true;
}

bool FtpClient::dele(const std::string& remote, std::string& errMsg) {
    if (!sendCmd("DELE " + remote, errMsg)) return false;
    return expectCode(250, errMsg);
}

bool FtpClient::rename(const std::string& from, const std::string& to, std::string& errMsg) {
    if (!sendCmd("RNFR " + from, errMsg)) return false;
    if (!expectCode(350, errMsg)) return false;
    if (!sendCmd("RNTO " + to, errMsg)) return false;
    return expectCode(250, errMsg);
}

} // namespace commands
} // namespace lep