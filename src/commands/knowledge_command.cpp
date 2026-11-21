#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include "configure/configure.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace lep {
namespace commands {

struct DocMeta {
    std::string describe, parent, status, contentType, version;
    std::string createTime, updateTime, importPath;
};

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

std::string nowStr() {
    auto t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                  tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                  tm.tm_hour, tm.tm_min, tm.tm_sec);
    return std::string(buf);
}

// 解析 YAML front matter，content 返回正文
DocMeta parseMeta(const std::string& raw, std::string& content) {
    DocMeta m;
    if (raw.size() < 4 || raw.compare(0, 3, "---") != 0) { content = raw; return m; }
    size_t end = raw.find("\n---", 3);
    if (end == std::string::npos) { content = raw; return m; }
    std::string yml = raw.substr(4, end - 4);
    content = raw.substr(end + 4);
    while (!content.empty() && content.front() == '\n') content.erase(0, 1);

    std::istringstream iss(yml);
    std::string line;
    while (std::getline(iss, line)) {
        auto c = line.find(':');
        if (c == std::string::npos) continue;
        std::string k = trimSpace(line.substr(0, c));
        std::string v = line.substr(c + 1);
        v.erase(0, v.find_first_not_of(" \t\""));
        v.erase(v.find_last_not_of(" \t\"") + 1);
        if (k == "describe") m.describe = v;
        else if (k == "parent") m.parent = v;
        else if (k == "status") m.status = v;
        else if (k == "content_type") m.contentType = v;
        else if (k == "version") m.version = v;
        else if (k == "create_time") m.createTime = v;
        else if (k == "update_time") m.updateTime = v;
        else if (k == "import") m.importPath = v;
    }
    return m;
}

std::string buildDocument(const DocMeta& meta, const std::string& content) {
    std::ostringstream oss;
    oss << "---\n";
    if (!meta.describe.empty()) oss << "describe: " << meta.describe << "\n";
    if (!meta.contentType.empty()) oss << "content_type: " << meta.contentType << "\n";
    if (!meta.version.empty()) oss << "version: \"" << meta.version << "\"\n";
    if (!meta.createTime.empty()) oss << "create_time: \"" << meta.createTime << "\"\n";
    if (!meta.updateTime.empty()) oss << "update_time: \"" << meta.updateTime << "\"\n";
    if (!meta.parent.empty()) oss << "parent: " << meta.parent << "\n";
    if (!meta.status.empty()) oss << "status: " << meta.status << "\n";
    if (!meta.importPath.empty()) oss << "import: " << meta.importPath << "\n";
    oss << "---\n" << content;
    return oss.str();
}

// resolveDocBase 返回知识库根目录（绝对路径）
std::string resolveDocBase() {
    std::string base = configure::getString("doc");
    if (base.empty()) base = "./doc";
    std::error_code ec;
    fs::path abs = fs::absolute(fs::path(base), ec);
    if (ec) return fs::path(base).lexically_normal().string();
    return abs.lexically_normal().string();
}

std::string resolveDocPath(const std::string& rel) {
    if (rel.empty()) return resolveDocBase();
    return (fs::path(resolveDocBase()) / rel).lexically_normal().string();
}

std::string getParamValue(const engine::Params& params, const std::string& key) {
    return params.getString(key);
}

} // namespace

class DocCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        // 操作优先级：delete > rename > read > upsert > search > list
        if (params.has("delete")) return del(params.getString("delete"));
        if (params.has("rename")) return ren(params.getString("rename"), params.getString("to"));
        if (params.has("read")) return rd(params.getString("read"), params.getString("range"));
        if (params.has("upsert")) return ups(params.getString("upsert"), params);
        if (!params.mainParam.empty()) return search(params.mainParam, params);
        return listDocs(params);
    }

    std::string getMeta() const override {
        return R"(## 知识库
doc

### 参数说明
id:参考id规则
sentry:参考sentry规则
page:可选，分页页码，默认1
size:可选，分页每页条数
upsert:可选，新增/更新知识文档路径，支持多级分类路径
describe:可选，文档单行描述信息
content:可选，文档主体内容，多行sentry模式
delete:可选，删除文档/分类目录路径，目录则递归删除内部全部内容
rename:可选，重命名源路径
to:可选，重命名目标路径
read:可选，读取指定知识文档内容
range:可选，字符偏移读取范围 start,end；end 留空代表读取到文件末尾

### 示例
- # 逐页查看知识库
doc#rt8s5a:
page:1

- # 全库关键词检索
doc#rt8s5a:需要检索的关键词或内容

- # 创建/更新知识文档
doc#rt8s5a:
upsert:./golang/main.md
describe:单行文档内容描述
content@00pis3:
具体文档内容
00pis3

- # 读取知识文档内容
doc#rt8s5a:
read:./test.md

- # 分段读取
doc#rt8s5a:
read:./spec/LEP.md
range:1,1000)";
    }

private:
    engine::Result del(const std::string& file) {
        std::string path = resolveDocPath(file);
        std::string base = resolveDocBase();
        std::error_code ec;

        if (!file.empty() && (file.back() == '/' || file.back() == '\\')) {
            fs::remove_all(path, ec);
            if (ec) return engine::Result::error("", "doc: delete directory failed: " + ec.message());
            cleanupEmptyDir(fs::path(path).parent_path().string(), base);
            return engine::Result::success("", "deleted directory: " + file);
        }

        if (!fs::remove(path, ec)) {
            return engine::Result::error("", "doc: delete failed: " + (ec ? ec.message() : "file not found"));
        }
        cleanupEmptyDir(fs::path(path).parent_path().string(), base);
        return engine::Result::success("", "deleted: " + file);
    }

    // cleanupEmptyDir 递归清理空目录，带边界保护
    void cleanupEmptyDir(const std::string& dirIn, const std::string& baseIn) {
        std::string dir = fs::path(dirIn).lexically_normal().string();
        std::string base = fs::path(baseIn).lexically_normal().string();

        if (dir == base) return;
        if (dir.size() <= base.size() || dir.compare(0, base.size(), base) != 0) return;

        std::error_code ec;
        if (!fs::is_directory(dir, ec)) return;
        if (!fs::is_empty(dir, ec) || ec) return;

        std::error_code rec;
        fs::remove(dir, rec);
        if (rec) return;
        cleanupEmptyDir(fs::path(dir).parent_path().string(), base);
    }

    engine::Result ren(const std::string& oldName, const std::string& newName) {
        if (newName.empty()) return engine::Result::error("", "doc: rename failed: missing to parameter");
        std::string src = resolveDocPath(oldName);
        std::string dst = resolveDocPath(newName);
        std::error_code ec;
        fs::create_directories(fs::path(dst).parent_path(), ec);
        fs::rename(src, dst, ec);
        if (ec) return engine::Result::error("", "doc: rename failed: " + ec.message());
        return engine::Result::success("", "renamed: " + oldName + " -> " + newName);
    }

    engine::Result rd(const std::string& file, const std::string& rangeStr) {
        if (file.empty()) return engine::Result::error("", "doc: missing file path");
        std::string path = resolveDocPath(file);

        std::ifstream f(path, std::ios::binary);
        if (!f) return engine::Result::error("", "doc: file not found: " + file);
        std::ostringstream oss;
        oss << f.rdbuf();
        f.close();

        std::string raw = oss.str();
        std::string content;
        DocMeta meta = parseMeta(raw, content);

        std::string fullText;
        if (!meta.describe.empty()) fullText = "describe: " + meta.describe + "\n" + content;
        else fullText = content;

        if (!rangeStr.empty()) {
            auto c = rangeStr.find(',');
            std::string startStr = (c == std::string::npos) ? rangeStr : rangeStr.substr(0, c);
            int startChar = 0;
            try { startChar = std::stoi(trimSpace(startStr)); } catch (...) {
                return engine::Result::error("", "doc: invalid start character in range");
            }
            if (startChar < 1) return engine::Result::error("", "doc: invalid start character in range");

            std::vector<std::string> runes;
            {
                size_t i = 0;
                while (i < fullText.size()) {
                    unsigned char ch = static_cast<unsigned char>(fullText[i]);
                    size_t len = 1;
                    if (ch < 0x80) len = 1;
                    else if ((ch & 0xE0) == 0xC0) len = 2;
                    else if ((ch & 0xF0) == 0xE0) len = 3;
                    else if ((ch & 0xF8) == 0xF0) len = 4;
                    if (i + len > fullText.size()) len = fullText.size() - i;
                    runes.push_back(fullText.substr(i, len));
                    i += len;
                }
            }
            int totalChars = static_cast<int>(runes.size());
            if (startChar > totalChars) {
                return engine::Result::error(
                    "", "doc: start char " + std::to_string(startChar) +
                            " exceeds total chars " + std::to_string(totalChars));
            }
            int endChar = totalChars;
            if (c != std::string::npos) {
                std::string endStr = trimSpace(rangeStr.substr(c + 1));
                if (!endStr.empty()) {
                    try { endChar = std::stoi(endStr); } catch (...) { endChar = totalChars; }
                    if (endChar < startChar || endChar > totalChars) endChar = totalChars;
                }
            }
            std::string sliced;
            for (int i = startChar - 1; i < endChar; ++i) sliced += runes[i];
            fullText = sliced;
        }

        return engine::Result::success("", fullText);
    }

    engine::Result ups(const std::string& file, const engine::Params& params) {
        std::string path = resolveDocPath(file);
        std::error_code ec;
        fs::create_directories(fs::path(path).parent_path(), ec);

        DocMeta oldMeta;
        std::string oldContent;
        {
            std::ifstream f(path, std::ios::binary);
            if (f) {
                std::ostringstream oss;
                oss << f.rdbuf();
                f.close();
                oldMeta = parseMeta(oss.str(), oldContent);
            }
        }

        DocMeta meta = oldMeta;
        std::string v;
        v = getParamValue(params, "describe"); if (!v.empty()) meta.describe = v;
        v = getParamValue(params, "parent");   if (!v.empty()) meta.parent = v;
        v = getParamValue(params, "status");   if (!v.empty()) meta.status = v;
        v = getParamValue(params, "content_type"); if (!v.empty()) meta.contentType = v;
        v = getParamValue(params, "version");  if (!v.empty()) meta.version = v;
        v = getParamValue(params, "import");   if (!v.empty()) meta.importPath = v;

        if (meta.createTime.empty()) meta.createTime = nowStr();
        meta.updateTime = nowStr();

        std::string newContent = getParamValue(params, "content");
        if (newContent.empty()) newContent = oldContent;

        std::ofstream of(path, std::ios::binary | std::ios::trunc);
        if (!of) return engine::Result::error("", "doc: write file failed");
        std::string doc = buildDocument(meta, newContent);
        of.write(doc.data(), static_cast<std::streamsize>(doc.size()));
        of.close();
        return engine::Result::success("", file);
    }

    engine::Result search(const std::string& keyword, const engine::Params& params) {
        int page = 1, size = 10;
        std::string pStr = params.getString("page");
        if (!pStr.empty()) { try { int n = std::stoi(pStr); if (n > 0) page = n; } catch (...) {} }
        std::string sStr = params.getString("size");
        if (!sStr.empty()) { try { int n = std::stoi(sStr); if (n > 0 && n <= 20) size = n; } catch (...) {} }

        std::string base = resolveDocBase();
        std::string kw = keyword;
        std::transform(kw.begin(), kw.end(), kw.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        struct Item { std::string rel, desc; };
        std::vector<Item> results;

        std::error_code ec;
        if (fs::exists(base, ec)) {
            for (auto it = fs::recursive_directory_iterator(base, ec);
                 !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
                const auto& entry = *it;
                std::error_code fec;
                if (!entry.is_regular_file(fec)) continue;
                if (entry.path().extension() != ".md") continue;

                std::ifstream f(entry.path(), std::ios::binary);
                if (!f) continue;
                std::ostringstream oss;
                oss << f.rdbuf();
                f.close();
                std::string raw = oss.str();

                std::string lower = raw;
                std::transform(lower.begin(), lower.end(), lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (lower.find(kw) == std::string::npos) continue;

                std::string content;
                DocMeta meta = parseMeta(raw, content);
                std::error_code relEc;
                std::string rel = fs::relative(entry.path(), base, relEc).generic_string();
                if (relEc) continue;
                results.push_back({rel, meta.describe});
            }
        }

        int total = static_cast<int>(results.size());
        if (total == 0) return engine::Result::success("", "no results found");

        int start = (page - 1) * size;
        if (start >= total) {
            return engine::Result::success(
                "", "page " + std::to_string(page) + " out of range (total pages: " +
                        std::to_string((total + size - 1) / size) + ")");
        }
        int end = std::min(start + size, total);

        std::ostringstream oss;
        oss << "page: " << page << ", size: " << size << ", total: " << total
            << ", pages: " << (total + size - 1) / size << "\n";
        for (int i = start; i < end; ++i) {
            if (!results[i].desc.empty()) oss << "- " << results[i].rel << ": " << results[i].desc << "\n";
            else oss << "- " << results[i].rel << "\n";
        }
        std::string s = oss.str();
        if (!s.empty() && s.back() == '\n') s.pop_back();
        return engine::Result::success("", s);
    }

    engine::Result listDocs(const engine::Params& params) {
        int page = 1, size = 10;
        std::string pStr = params.getString("page");
        if (!pStr.empty()) { try { int n = std::stoi(pStr); if (n > 0) page = n; } catch (...) {} }
        std::string sStr = params.getString("size");
        if (!sStr.empty()) { try { int n = std::stoi(sStr); if (n > 0 && n <= 20) size = n; } catch (...) {} }

        std::string base = resolveDocBase();
        std::error_code ec;
        if (!fs::exists(base, ec)) return engine::Result::success("", "doc base is empty");

        struct FileInfo { std::string rel; fs::file_time_type modTime; };
        std::vector<FileInfo> files;
        for (auto it = fs::recursive_directory_iterator(base, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            const auto& entry = *it;
            std::error_code fec;
            if (!entry.is_regular_file(fec)) continue;
            if (entry.path().extension() != ".md") continue;
            std::error_code relEc;
            std::string rel = fs::relative(entry.path(), base, relEc).generic_string();
            if (relEc) continue;
            std::error_code tec;
            auto mt = entry.last_write_time(tec);
            if (tec) continue;
            files.push_back({rel, mt});
        }

        if (files.empty()) return engine::Result::success("", "doc base is empty");

        std::sort(files.begin(), files.end(),
                  [](const FileInfo& a, const FileInfo& b) { return a.modTime > b.modTime; });

        int total = static_cast<int>(files.size());
        int start = (page - 1) * size;
        if (start >= total) {
            return engine::Result::success(
                "", "page " + std::to_string(page) + " out of range (total pages: " +
                        std::to_string((total + size - 1) / size) + ")");
        }
        int end = std::min(start + size, total);

        std::ostringstream oss;
        oss << "page: " << page << ", size: " << size << ", total: " << total
            << ", pages: " << (total + size - 1) / size << "\n";
        for (int i = start; i < end; ++i) {
            std::string path = (fs::path(base) / files[i].rel).string();
            std::ifstream f(path, std::ios::binary);
            if (!f) continue;
            std::ostringstream fr;
            fr << f.rdbuf();
            f.close();
            std::string content;
            DocMeta meta = parseMeta(fr.str(), content);
            if (!meta.describe.empty()) oss << "- " << files[i].rel << ": " << meta.describe << "\n";
            else oss << "- " << files[i].rel << "\n";
        }
        std::string s = oss.str();
        if (!s.empty() && s.back() == '\n') s.pop_back();
        return engine::Result::success("", s);
    }
};

static struct DocRegistrar {
    DocRegistrar() {
        auto cmd = std::make_shared<DocCommand>();
        engine::getDefaultRegister().registerCommand("doc", cmd);
        // 保留旧名别名，避免现有调用失效
        engine::getDefaultRegister().registerCommand("knowledge", cmd);
    }
} _doc_reg;

} // namespace commands
} // namespace lep