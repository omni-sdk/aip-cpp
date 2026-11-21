#ifdef _WIN32

#include "commands/fetch_http.h"

#include <windows.h>
#include <winhttp.h>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>

#pragma comment(lib, "winhttp.lib")

namespace lep {
namespace commands {

namespace fs = std::filesystem;

namespace {

// 将 UTF-8 转为宽字符
std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int need = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (need <= 0) return L"";
    std::wstring out(static_cast<size_t>(need), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &out[0], need);
    return out;
}

// 将宽字符转为 UTF-8
std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return "";
    int need = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                                   nullptr, 0, nullptr, nullptr);
    if (need <= 0) return "";
    std::string out(static_cast<size_t>(need), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                        &out[0], need, nullptr, nullptr);
    return out;
}

// 解析 URL：返回 scheme、host、port、path
struct ParsedUrl {
    bool ok = false;
    bool https = false;
    std::wstring host;
    int port = 80;
    std::wstring path;
    std::string errorMsg;
};

ParsedUrl parseUrl(const std::string& url) {
    ParsedUrl p;
    std::string rest = url;

    if (rest.rfind("http://", 0) == 0) {
        p.https = false;
        p.port = 80;
        rest = rest.substr(7);
    } else if (rest.rfind("https://", 0) == 0) {
        p.https = true;
        p.port = 443;
        rest = rest.substr(8);
    } else {
        p.errorMsg = "invalid url scheme, must be http:// or https://";
        return p;
    }

    std::string hostPort;
    std::string path;
    auto slash = rest.find('/');
    if (slash == std::string::npos) {
        hostPort = rest;
        path = "/";
    } else {
        hostPort = rest.substr(0, slash);
        path = rest.substr(slash);
    }

    auto colon = hostPort.find(':');
    if (colon != std::string::npos) {
        std::string portStr = hostPort.substr(colon + 1);
        hostPort = hostPort.substr(0, colon);
        try { p.port = std::stoi(portStr); } catch (...) {
            p.errorMsg = "invalid port";
            return p;
        }
    }

    if (hostPort.empty()) {
        p.errorMsg = "missing host";
        return p;
    }

    p.host = utf8ToWide(hostPort);
    p.path = utf8ToWide(path);
    p.ok = true;
    return p;
}

// 关闭 WinHTTP 句柄
struct WinHttpHandles {
    HINTERNET session = nullptr;
    HINTERNET connect = nullptr;
    HINTERNET request = nullptr;
    ~WinHttpHandles() {
        if (request) WinHttpCloseHandle(request);
        if (connect) WinHttpCloseHandle(connect);
        if (session) WinHttpCloseHandle(session);
    }
};

std::string formatSize(long long bytes) {
    if (bytes < 1024) return std::to_string(bytes) + " B";
    const char* units[] = {"KB", "MB", "GB", "TB"};
    double v = static_cast<double>(bytes) / 1024.0;
    int i = 0;
    while (v >= 1024.0 && i < 3) { v /= 1024.0; ++i; }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.1f %s", v, units[i]);
    return std::string(buf);
}

std::string formatSpeed(long long bytes, long long elapsedMs) {
    if (elapsedMs <= 0) return "N/A";
    double speed = static_cast<double>(bytes) / (static_cast<double>(elapsedMs) / 1000.0);
    if (speed < 1024) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.0f B/s", speed);
        return std::string(buf);
    }
    if (speed < 1024 * 1024) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.1f KB/s", speed / 1024.0);
        return std::string(buf);
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f MB/s", speed / (1024.0 * 1024.0));
    return std::string(buf);
}

} // namespace

HttpResponse httpDo(const HttpRequest& req) {
    HttpResponse resp;

    ParsedUrl p = parseUrl(req.url);
    if (!p.ok) { resp.errorMsg = p.errorMsg; return resp; }

    WinHttpHandles h;

    h.session = WinHttpOpen(L"LEP-Fetch/1.0",
                            req.proxy.empty() ? WINHTTP_ACCESS_TYPE_DEFAULT_PROXY
                                              : WINHTTP_ACCESS_TYPE_NAMED_PROXY,
                            req.proxy.empty() ? WINHTTP_NO_PROXY_NAME : utf8ToWide(req.proxy).c_str(),
                            WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h.session) { resp.errorMsg = "WinHttpOpen failed"; return resp; }

    int timeoutMs = (req.timeoutSeconds > 0 ? req.timeoutSeconds : 30) * 1000;
    WinHttpSetTimeouts(h.session, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    h.connect = WinHttpConnect(h.session, p.host.c_str(),
                               static_cast<INTERNET_PORT>(p.port), 0);
    if (!h.connect) { resp.errorMsg = "WinHttpConnect failed"; return resp; }

    std::wstring method = utf8ToWide(req.method);
    if (method.empty()) method = L"GET";

    h.request = WinHttpOpenRequest(h.connect, method.c_str(), p.path.c_str(),
                                   nullptr, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES,
                                   p.https ? WINHTTP_FLAG_SECURE : 0);
    if (!h.request) { resp.errorMsg = "WinHttpOpenRequest failed"; return resp; }

    // 设置请求头
    for (const auto& kv : req.headers) {
        std::wstring header = utf8ToWide(kv.first + ": " + kv.second);
        WinHttpAddRequestHeaders(h.request, header.c_str(),
                                 static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);
    }

    BOOL sent = WinHttpSendRequest(
        h.request,
        WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        req.body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)req.body.data(),
        static_cast<DWORD>(req.body.size()),
        static_cast<DWORD>(req.body.size()), 0);

    if (!sent) {
        resp.errorMsg = "WinHttpSendRequest failed, code=" + std::to_string(GetLastError());
        return resp;
    }

    if (!WinHttpReceiveResponse(h.request, nullptr)) {
        resp.errorMsg = "WinHttpReceiveResponse failed, code=" + std::to_string(GetLastError());
        return resp;
    }

    DWORD statusCode = 0;
    DWORD size = sizeof(statusCode);
    WinHttpQueryHeaders(h.request,
                        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &size,
                        WINHTTP_NO_HEADER_INDEX);
    resp.statusCode = static_cast<int>(statusCode);

    // 读取响应体
    std::string body;
    DWORD avail = 0;
    do {
        avail = 0;
        if (!WinHttpQueryDataAvailable(h.request, &avail)) break;
        if (avail == 0) break;
        std::string chunk(avail, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(h.request, &chunk[0], avail, &read)) break;
        if (read == 0) break;
        chunk.resize(read);
        body += chunk;
    } while (avail > 0);

    resp.body = body;
    resp.ok = true;
    return resp;
}

bool httpDownload(const std::string& url, const std::string& savePath,
                  int timeoutSeconds, const std::string& proxy,
                  std::string& outMessage, std::string& errMsg) {
    std::string tmpPath = savePath + ".tmp";

    // 断点续传：检查 .tmp 已有大小
    long long startOffset = 0;
    {
        std::error_code ec;
        if (fs::exists(tmpPath, ec)) {
            auto sz = fs::file_size(tmpPath, ec);
            if (!ec) startOffset = static_cast<long long>(sz);
        }
    }

    ParsedUrl p = parseUrl(url);
    if (!p.ok) { errMsg = p.errorMsg; return false; }

    WinHttpHandles h;
    h.session = WinHttpOpen(L"LEP-Fetch-Download/1.0",
                            proxy.empty() ? WINHTTP_ACCESS_TYPE_DEFAULT_PROXY
                                          : WINHTTP_ACCESS_TYPE_NAMED_PROXY,
                            proxy.empty() ? WINHTTP_NO_PROXY_NAME : utf8ToWide(proxy).c_str(),
                            WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h.session) { errMsg = "WinHttpOpen failed"; return false; }

    int timeoutMs = (timeoutSeconds > 0 ? timeoutSeconds : 30) * 1000;
    WinHttpSetTimeouts(h.session, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

    h.connect = WinHttpConnect(h.session, p.host.c_str(),
                               static_cast<INTERNET_PORT>(p.port), 0);
    if (!h.connect) { errMsg = "WinHttpConnect failed"; return false; }

    h.request = WinHttpOpenRequest(h.connect, L"GET", p.path.c_str(),
                                   nullptr, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES,
                                   p.https ? WINHTTP_FLAG_SECURE : 0);
    if (!h.request) { errMsg = "WinHttpOpenRequest failed"; return false; }

    WinHttpAddRequestHeaders(h.request, L"User-Agent: LEP-Fetch-Download/1.0",
                             static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);

    if (startOffset > 0) {
        std::wstring range = L"Range: bytes=" + std::to_wstring(startOffset) + L"-";
        WinHttpAddRequestHeaders(h.request, range.c_str(),
                                 static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD);
    }

    if (!WinHttpSendRequest(h.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        errMsg = "WinHttpSendRequest failed";
        return false;
    }
    if (!WinHttpReceiveResponse(h.request, nullptr)) {
        errMsg = "WinHttpReceiveResponse failed";
        return false;
    }

    DWORD statusCode = 0;
    DWORD sz = sizeof(statusCode);
    WinHttpQueryHeaders(h.request,
                        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &sz,
                        WINHTTP_NO_HEADER_INDEX);

    if (statusCode >= 400) {
        errMsg = "HTTP " + std::to_string(statusCode);
        return false;
    }

    // 服务器不支持 Range 时从头开始
    if (startOffset > 0 && statusCode == 200) {
        startOffset = 0;
        std::error_code ec;
        fs::remove(tmpPath, ec);
    }

    std::error_code ec;
    fs::create_directories(fs::path(tmpPath).parent_path(), ec);

    std::ios::openmode mode = std::ios::binary | std::ios::out;
    if (startOffset > 0) mode |= std::ios::app;
    else mode |= std::ios::trunc;

    std::ofstream out(tmpPath, mode);
    if (!out) { errMsg = "open tmp file failed"; return false; }

    auto startTime = std::chrono::steady_clock::now();
    long long downloaded = startOffset;

    DWORD avail = 0;
    do {
        avail = 0;
        if (!WinHttpQueryDataAvailable(h.request, &avail)) break;
        if (avail == 0) break;
        std::string chunk(avail, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(h.request, &chunk[0], avail, &read)) {
            out.close();
            errMsg = "WinHttpReadData failed";
            return false;
        }
        if (read == 0) break;
        out.write(chunk.data(), static_cast<std::streamsize>(read));
        if (!out) {
            out.close();
            errMsg = "write file failed";
            return false;
        }
        downloaded += static_cast<long long>(read);
    } while (avail > 0);

    out.close();

    auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - startTime).count();

    std::error_code rec;
    fs::rename(tmpPath, savePath, rec);
    if (rec) {
        // 目标已存在时先删除再重命名
        std::error_code dec;
        fs::remove(savePath, dec);
        fs::rename(tmpPath, savePath, rec);
        if (rec) { errMsg = "rename failed: " + rec.message(); return false; }
    }

    outMessage = "downloaded " + formatSize(downloaded) + " in " +
                 std::to_string(elapsedMs) + "ms (" + formatSpeed(downloaded, elapsedMs) + ")";
    return true;
}

} // namespace commands
} // namespace lep

#endif // _WIN32