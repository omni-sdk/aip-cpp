#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/encoding.h"
#include "engine/workspace.h"
#include "engine/result.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace aip {
namespace commands {

namespace {

bool isDirPath(const std::string& path) {
    if (path.empty()) return false;
    return path.back() == '/' || path.back() == '\\';
}

std::string ensureDirSuffix(const std::string& path) {
    if (path.empty()) return path;
    if (path.back() != '/' && path.back() != '\\') return path + "/";
    return path;
}

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

bool writeBytes(const std::string& path, const std::string& bytes, std::string& errMsg) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) { errMsg = "cannot open file for writing"; return false; }
    f.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (!f) { errMsg = "write file failed"; return false; }
    f.close();
    return true;
}

} // namespace

class MakeCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "make: missing path");


        std::string content = params.getString("text");
        std::string encodingStr = engine::normalizeEncoding(params.getString("encoding"));
        if (encodingStr.empty()) encodingStr = "utf-8";

        if (!engine::isEncodingSupported(encodingStr)) {
            return engine::Result::error("", "make encoding failed: unsupported encoding: " + encodingStr);
        }

        if (relPath.find('\n') != std::string::npos) {
            return makeMultiple(relPath, content, encodingStr);
        }
        return makeSingle(relPath, content, encodingStr);
    }

    std::string getMeta() const override {
        return R"(## 创建文件、目录
make

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:目标路径；末尾带 / 表示创建目录，否则创建文件（可多行批量）
text:可选，文件内容，多行sentry模式
encoding:可选，文件编码[utf8|utf16|utf16le|utf16be|gbk|gb2312|gb18030|big5]，默认utf8

### 示例
- # 创建单个目录
make#c8gh7s:./temp/

- # 批量创建目录
make#c8gh7s@998s5a:
./template1/
./template2/
998s5a

- # 创建文件并写入内容
make#c8gh7s:./temp/a.txt
text@X5k2p9:
Hello, world!
X5k2p9)";
    }

private:
    engine::Result makeSingle(const std::string& relPath, const std::string& content,
                              const std::string& encoding) {
        if (isDirPath(relPath)) {
            std::string path = engine::resolvePath(relPath);
            std::string pathNoSlash = path;
            while (!pathNoSlash.empty() && (pathNoSlash.back() == '/' || pathNoSlash.back() == '\\')) {
                pathNoSlash.pop_back();
            }
            std::error_code ec;
            if (!pathNoSlash.empty() && fs::exists(pathNoSlash, ec) && !fs::is_directory(pathNoSlash, ec)) {
                return engine::Result::error("", "make: path already exists as file: " + engine::toRelativePath(pathNoSlash));
            }
            fs::create_directories(path, ec);
            if (ec) return engine::Result::error("", "make directory failed: " + ec.message());
            return engine::Result::success("", ensureDirSuffix(engine::toRelativePath(path)));
        }

        std::string path = engine::resolvePath(relPath);
        std::error_code ec;
        if (fs::is_directory(path, ec)) {
            return engine::Result::error("", "make: path already exists as directory: " + engine::toRelativePath(path));
        }
        fs::path parent = fs::path(path).parent_path();
        if (!parent.empty() && parent.string() != "." && !fs::is_directory(parent, ec)) {
            fs::create_directories(parent, ec);
            if (ec) return engine::Result::error("", "make parent directory failed: " + ec.message());
        }

        std::string encoded;
        std::string errMsg;
        if (!engine::encodeFromUtf8(content, encoding, encoded, errMsg)) {
            return engine::Result::error("", "make encoding failed: " + errMsg);
        }

        if (!writeBytes(path, encoded, errMsg)) {
            return engine::Result::error("", "make file failed: " + errMsg);
        }
        return engine::Result::success("", engine::toRelativePath(path));
    }

    engine::Result makeMultiple(const std::string& pathsStr, const std::string& content,
                                const std::string& encoding) {
        std::istringstream iss(pathsStr);
        std::string line;
        std::vector<std::string> results;

        std::string encoded;
        std::string errMsg;
        if (!engine::encodeFromUtf8(content, encoding, encoded, errMsg)) {
            return engine::Result::error("", "make encoding failed: " + errMsg);
        }

        while (std::getline(iss, line)) {
            line = trimSpace(line);
            if (line.empty()) continue;

            if (isDirPath(line)) {
                std::string path = engine::resolvePath(line);
                std::string pathNoSlash = path;
                while (!pathNoSlash.empty() && (pathNoSlash.back() == '/' || pathNoSlash.back() == '\\')) {
                    pathNoSlash.pop_back();
                }
                std::error_code ec;
                if (!pathNoSlash.empty() && fs::exists(pathNoSlash, ec) && !fs::is_directory(pathNoSlash, ec)) {
                    return engine::Result::error("", "make: path already exists as file: " + engine::toRelativePath(pathNoSlash));
                }
                fs::create_directories(path, ec);
                if (ec) return engine::Result::error("", "make directory failed: " + ec.message());
                results.push_back(ensureDirSuffix(engine::toRelativePath(path)));
            } else {
                std::string path = engine::resolvePath(line);
                std::error_code ec;
                if (fs::is_directory(path, ec)) {
                    return engine::Result::error("", "make: path already exists as directory: " + engine::toRelativePath(path));
                }
                fs::path parent = fs::path(path).parent_path();
                if (!parent.empty() && parent.string() != "." && !fs::is_directory(parent, ec)) {
                    fs::create_directories(parent, ec);
                    if (ec) return engine::Result::error("", "make parent directory failed: " + ec.message());
                }
                if (!writeBytes(path, encoded, errMsg)) {
                    return engine::Result::error("", "make file failed: " + errMsg);
                }
                results.push_back(engine::toRelativePath(path));
            }
        }

        if (results.empty()) return engine::Result::success("", std::string(""));
        std::ostringstream joined;
        for (size_t i = 0; i < results.size(); ++i) {
            if (i > 0) joined << "\n";
            joined << results[i];
        }
        return engine::Result::success("", joined.str());
    }
};

static struct MakeRegistrar {
    MakeRegistrar() { engine::getDefaultRegister().registerCommand("make", std::make_shared<MakeCommand>()); }
} _make_reg;

} // namespace commands
} // namespace aip