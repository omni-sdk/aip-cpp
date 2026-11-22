#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace aip {
namespace commands {

// FtpEntry LIST 返回的单条目录项
struct FtpEntry {
    std::string type;   // d / -
    uint64_t size = 0;
    std::string name;
};

// FtpClient 最小 FTP 协议客户端（控制连接 + PASV 数据连接）
class FtpClient {
public:
    FtpClient();
    ~FtpClient();

    FtpClient(const FtpClient&) = delete;
    FtpClient& operator=(const FtpClient&) = delete;

    // connect 建立控制连接并读取欢迎语
    bool connect(const std::string& host, int port, std::string& errMsg);

    // login 发送 USER/PASS
    bool login(const std::string& user, const std::string& pass, std::string& errMsg);

    // quit 发送 QUIT 并关闭
    void quit();

    // pwd 获取当前目录
    bool pwd(std::string& out, std::string& errMsg);

    // cwd 切换目录
    bool cwd(const std::string& dir, std::string& errMsg);

    // cdup 切换到上级目录
    bool cdup(std::string& errMsg);

    // list 获取详细列表
    bool list(std::vector<FtpEntry>& out, std::string& errMsg);

    // nlst 获取文件名列表
    bool nlst(std::vector<std::string>& out, std::string& errMsg);

    // retr 下载远程文件到本地路径
    bool retr(const std::string& remote, const std::string& localAbs, std::string& errMsg);

    // stor 上传本地文件到远程
    bool stor(const std::string& localAbs, const std::string& remote, std::string& errMsg);

    // dele 删除远程文件
    bool dele(const std::string& remote, std::string& errMsg);

    // rename 重命名远程文件
    bool rename(const std::string& from, const std::string& to, std::string& errMsg);

    // isOpen 是否已连接
    bool isOpen() const { return sock_ != -1; }

private:
    int sock_ = -1;

    bool sendCmd(const std::string& cmd, std::string& errMsg);
    bool readReply(int& code, std::string& text, std::string& errMsg);
    bool readLine(std::string& line, std::string& errMsg);
    bool expectCode(int want, std::string& errMsg);

    // pasv 进入被动模式，返回数据连接端口
    bool pasv(int& port, std::string& errMsg);

    // openData 建立数据连接
    bool openData(int dataPort, int& dataSock, std::string& errMsg);

    // 设置二进制传输模式
    bool setBinary(std::string& errMsg);

    // 接收完整数据连接内容
    bool recvAll(int dataSock, std::string& out, std::string& errMsg);

    // 发送完整数据到数据连接
    bool sendAll(int dataSock, const std::string& data, std::string& errMsg);
};

} // namespace commands
} // namespace aip