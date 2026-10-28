#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include "commands/fetch_http.h"
#include "commands/fetch_extract.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

std::string lowerAscii(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::vector<std::pair<std::string, std::string>> parseHeaderBlock(const std::string& block) {
    std::vector<std::pair<std::string, std::string>> headers;
    size_t pos = 0;
    while (pos <= block.size()) {
        size_t nl = block.find('\n', pos);
        std::string line = (nl == std::string::npos) ? block.substr(pos) : block.substr(pos, nl - pos);
        pos = (nl == std::string::npos) ? block.size() + 1 : nl + 1;

        line = trimSpace(line);
        if (line.empty()) continue;
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = trimSpace(line.substr(0, colon));
        std::string value = trimSpace(line.substr(colon + 1));
        if (!key.empty()) headers.emplace_back(key, value);
    }
    return headers;
}

bool hasHeader(const std::vector<std::pair<std::string, std::string>>& headers,
               const std::string& name) {
    std::string target = lowerAscii(name);
    for (const auto& kv : headers) {
        if (lowerAscii(kv.first) == target) return true;
    }
    return false;
}

std::string extractByMode(const std::string& body, const std::string& mode) {
    if (mode == "text") return fetchExtractText(body);
    if (mode == "links") return fetchExtractLinks(body);
    if (mode == "html") return fetchExtractHtml(body);
    if (mode == "json") return fetchExtractJson(body);
    if (mode == "structured") return fetchExtractStructured(body);
    if (mode == "markdown") return fetchExtractMarkdown(body);
    if (mode == "table") return fetchExtractTable(body);
    if (mode == "meta") return fetchExtractMeta(body);
    return body;
}

bool isValidMode(const std::string& mode) {
    return mode == "text" || mode == "links" || mode == "html" || mode == "json" ||
           mode == "structured" || mode == "markdown" || mode == "table" || mode == "meta";
}

} // namespace

class FetchCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string url = params.mainParam;
        if (url.empty()) return engine::Result::error("", "fetch: missing URL");

        std::string method = params.getString("method");
        if (method.empty()) method = "GET";
        method = lowerAscii(method);
        std::transform(method.begin(), method.end(), method.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });

        static const char* kMethods[] = {"GET", "POST", "PUT", "PATCH", "DELETE", "HEAD", "OPTIONS"};
        bool methodOk = false;
        for (const char* m : kMethods) if (method == m) { methodOk = true; break; }
        if (!methodOk) return engine::Result::error("", "fetch: invalid method: " + method);

        int timeout = 30;
        {
            std::string ts = params.getString("timeout");
            if (!ts.empty()) {
                try { timeout = std::stoi(ts); } catch (...) { timeout = 30; }
                if (timeout <= 0) timeout = 30;
            }
        }

        std::string savePath = params.getString("save");
        bool async = params.getString("async") == "true";

        std::string mode = lowerAscii(params.getString("mode"));
        if (mode.empty() && savePath.empty()) mode = "links";
        if (!mode.empty() && !isValidMode(mode)) {
            return engine::Result::error("", "fetch: invalid mode: " + mode);
        }

        std::string proxy = params.getString("proxy");

        if (!savePath.empty()) {
            std::string absSave = engine::resolvePath(savePath);
            if (async) {
                std::thread([url, absSave, timeout, proxy]() {
                    std::string msg, err;
                    httpDownload(url, absSave, timeout, proxy, msg, err);
                }).detach();
                engine::Result r = engine::Result::success(
                    "", "async download started, will save to " + engine::toRelativePath(absSave));
                r.code = "10";
                r.text = "async pending";
                return r;
            }

            std::string msg, err;
            if (!httpDownload(url, absSave, timeout, proxy, msg, err)) {
                return engine::Result::error("", "fetch: " + err);
            }
            return engine::Result::success(
                "", msg + ", saved to " + engine::toRelativePath(absSave));
        }

        HttpRequest req;
        req.url = url;
        req.method = method;
        req.timeoutSeconds = timeout;
        req.proxy = proxy;

        if (params.has("header")) {
            req.headers = parseHeaderBlock(params.getString("header"));
        }
        if (!hasHeader(req.headers, "user-agent")) {
            req.headers.emplace_back("User-Agent", "AIP-Fetch/1.0");
        }

        if (params.has("payload")) {
            req.body = params.getString("payload");
            if (!hasHeader(req.headers, "content-type")) {
                req.headers.emplace_back("Content-Type", "application/json; charset=UTF-8");
            }
        }

        HttpResponse resp = httpDo(req);

        if (!resp.ok) {
            return engine::Result::error("", "fetch: request failed: " + resp.errorMsg);
        }

        std::string output = extractByMode(resp.body, mode);

        if (resp.statusCode >= 400) {
            return engine::Result::error(
                "", "HTTP " + std::to_string(resp.statusCode) + ": " + output);
        }

        return engine::Result::success("", output);
    }

    std::string getMeta() const override {
        return R"(## 访问网络接口、网页、下载文件（不执行 JavaScript）
fetch

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:请求URL
method:可选，请求方式[get|post|put|patch|delete|head|options]，默认get
timeout:可选，请求超时（秒），默认30
payload:可选，请求体数据，单行或多行sentry模式
save:可选，将响应内容保存至本地文件，设置后 mode 失效
async:可选，true 开启异步下载，默认false
mode:可选，内容解析模式[text|links|html|json|structured|markdown|table|meta]，默认links
proxy:可选，代理地址
header:可选，请求头配置，多行sentry模式

### 示例
- # GET 请求
fetch#rt8s5a:https://api.example.com/data

- # POST 单行 payload
fetch#rt8s5a:https://api.example.com/data
method:post
payload:{"name":"test","value":123}

- # 保存响应到文件
fetch#rt8s5a:https://example.com/file.pdf
save:./file.pdf

- # 网页内容解析 links 模式
fetch#rt8s5a:https://example.com/article
mode:links)";
    }
};

static struct FetchRegistrar {
    FetchRegistrar() { engine::getDefaultRegister().registerCommand("fetch", std::make_shared<FetchCommand>()); }
} _fetch_reg;

} // namespace commands
} // namespace aip