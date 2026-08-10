#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <map>

namespace aip {
namespace commands {

class KnowledgeCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string action = params.mainParam;
        std::string upsert = params.getString("upsert");
        std::string read = params.getString("read");
        std::string del = params.getString("delete");
        std::string rename = params.getString("rename");
        std::string to = params.getString("to");
        std::string content = params.getString("content");

        if (!upsert.empty()) {
            std::string path = engine::resolvePath("knowledge/" + upsert);
            auto parent = std::filesystem::path(path).parent_path();
            if (!parent.empty()) std::filesystem::create_directories(parent);
            std::ofstream f(path);
            if (f) f << content;
            f.close();
            return engine::Result::success("", "knowledge: upsert " + upsert);
        }
        if (!read.empty()) {
            std::string path = engine::resolvePath("knowledge/" + read);
            std::ifstream f(path);
            if (!f) return engine::Result::fileNotFound("", read);
            std::ostringstream oss;
            oss << f.rdbuf();
            return engine::Result::success("", oss.str());
        }
        if (!del.empty()) {
            std::string path = engine::resolvePath("knowledge/" + del);
            std::filesystem::remove_all(path);
            return engine::Result::success("", "knowledge: deleted " + del);
        }
        if (!rename.empty() && !to.empty()) {
            std::string src = engine::resolvePath("knowledge/" + rename);
            std::string dst = engine::resolvePath("knowledge/" + to);
            std::filesystem::rename(src, dst);
            return engine::Result::success("", "knowledge: renamed " + rename);
        }

        // 默认搜索/列表
        std::string searchPath = engine::resolvePath("knowledge");
        if (!std::filesystem::exists(searchPath)) return engine::Result::success("", "");
        std::ostringstream oss;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(searchPath)) {
            if (entry.is_regular_file()) {
                oss << engine::toRelativePath(entry.path().string()) << "\n";
            }
        }
        std::string s = oss.str();
        if (!s.empty()) s.pop_back();
        return engine::Result::success("", s);
    }
};

static struct KnowledgeReg { KnowledgeReg() { engine::getDefaultRegister().registerCommand("knowledge", std::make_shared<KnowledgeCommand>()); } } _knowledge_reg;

} }