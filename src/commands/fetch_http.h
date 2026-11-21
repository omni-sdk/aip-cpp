#pragma once

#include <string>
#include <utility>
#include <vector>

namespace lep {
namespace commands {

// HttpRequest HTTP 请求参数
struct HttpRequest {
    std::string url;
    std::string method = "GET";
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    int timeoutSeconds = 30;
    std::string proxy;
};

// HttpResponse HTTP 响应
struct HttpResponse {
    bool ok = false;
    int statusCode = 0;
    std::string body;
    std::string errorMsg;
};

// httpDo 执行一次 HTTP 请求（不执行 JavaScript）。
HttpResponse httpDo(const HttpRequest& req);

// httpDownload 下载文件到本地路径，支持断点续传（.tmp 临时文件）。
// 成功时 outMessage 描述下载结果（大小、耗时、速度）。
bool httpDownload(const std::string& url, const std::string& savePath,
                  int timeoutSeconds, const std::string& proxy,
                  std::string& outMessage, std::string& errMsg);

} // namespace commands
} // namespace lep