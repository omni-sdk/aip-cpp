#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include "commands/archive_zip.h"
#include "commands/archive_tar.h"

#include <algorithm>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace lep {
namespace commands {

namespace {

std::string lowerAscii(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

bool endsWith(const std::string& s, const std::string& suffix) {
    if (s.size() < suffix.size()) return false;
    return s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

} // namespace

class UnzipCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string srcRel = params.mainParam;
        if (srcRel.empty()) return engine::Result::error("", "unzip: missing source path");

        std::string dstRel = params.getString("to");
        if (dstRel.empty()) return engine::Result::error("", "unzip: missing destination path (to param)");

        std::string src = engine::resolvePath(srcRel);
        std::string dst = engine::resolvePath(dstRel);

        std::error_code ec;
        if (!fs::exists(src, ec)) {
            return engine::Result::error("", "unzip: source file not found: " + srcRel);
        }

        std::string lowerSrc = lowerAscii(src);
        std::string errMsg;
        bool ok = false;

        if (endsWith(lowerSrc, ".zip")) {
            ok = zipExtract(src, dst, errMsg);
        } else if (endsWith(lowerSrc, ".tar")) {
            ok = tarExtract(src, dst, errMsg);
        } else if (endsWith(lowerSrc, ".tar.gz") || endsWith(lowerSrc, ".tgz") ||
                   endsWith(lowerSrc, ".tar.bz2") || endsWith(lowerSrc, ".tbz2")) {
            return engine::Result::error(
                "", "unzip: gzip/bzip2 archives not supported in this build; use zip or tar");
        } else {
            // 默认按 zip 尝试
            ok = zipExtract(src, dst, errMsg);
        }

        if (!ok) return engine::Result::error("", "unzip: " + errMsg);
        return engine::Result::success("", engine::toRelativePath(dst));
    }

    std::string getMeta() const override {
        return R"(## 解压文件
unzip

### 参数说明
id:参考id规则
sentry:参考sentry规则
path:待解压压缩包源路径
to:解压输出目录路径

### 示例
- # 解压 ./project_backup.zip 到 ./restored/
unzip#rt8s5a:./project_backup.zip
to:./restored/)";
    }
};

static struct UnzipRegistrar {
    UnzipRegistrar() { engine::getDefaultRegister().registerCommand("unzip", std::make_shared<UnzipCommand>()); }
} _unzip_reg;

} // namespace commands
} // namespace lep