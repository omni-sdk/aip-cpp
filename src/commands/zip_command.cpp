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

namespace aip {
namespace commands {

namespace {

std::string lowerAscii(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

} // namespace

class ZipCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string srcRel = params.mainParam;
        if (srcRel.empty()) return engine::Result::error("", "zip: missing source path");

        std::string dstRel = params.getString("to");
        if (dstRel.empty()) return engine::Result::error("", "zip: missing destination path (to param)");

        std::string src = engine::resolvePath(srcRel);
        std::string dst = engine::resolvePath(dstRel);

        std::string format = lowerAscii(params.getString("format"));
        if (format.empty()) format = "zip";

        std::string errMsg;
        bool ok = false;

        if (format == "zip") {
            ok = zipCreate(src, dst, errMsg);
        } else if (format == "tar") {
            ok = tarCreate(src, dst, errMsg);
        } else if (format == "tar.gz") {
            return engine::Result::error(
                "", "zip: format tar.gz requires gzip, not supported in this build; use tar or zip");
        } else if (format == "tar.bz2") {
            return engine::Result::error(
                "", "zip: format tar.bz2 requires bzip2, not supported in this build; use tar or zip");
        } else {
            return engine::Result::error("", "zip: unsupported format: " + format);
        }

        if (!ok) return engine::Result::error("", "zip: " + errMsg);
        return engine::Result::success("", engine::toRelativePath(dst));
    }

    std::string getMeta() const override {
        return R"(## 压缩文件、目录
zip

### 参数说明
id:参考id规则
sentry:参考sentry规则
path:需要压缩的源文件/目录路径
to:压缩包输出路径
format:可选，压缩格式[zip|tar]，默认zip
level:可选，压缩等级1-9（当前版本仅 store，忽略此参数）

### 示例
- # 将 ./project 压缩输出为 project_backup.zip
zip#rt8s5a:./project
to:./project_backup.zip
format:zip)";
    }
};

static struct ZipRegistrar {
    ZipRegistrar() { engine::getDefaultRegister().registerCommand("zip", std::make_shared<ZipCommand>()); }
} _zip_reg;

} // namespace commands
} // namespace aip