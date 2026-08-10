#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace aip {
namespace commands {

class ReplaceCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "replace: missing path");
        std::string path = engine::resolvePath(relPath);
        std::string raw = params.getString("raw");
        std::string to = params.getString("new");
        if (to.empty()) to = params.getString("to");

        if (raw.empty() || to.empty()) return engine::Result::error("", "replace: missing raw or new content");

        if (std::filesystem::is_directory(path)) {
            int count = 0;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(path)) {
                if (!entry.is_regular_file()) continue;
                std::ifstream f(entry.path());
                if (!f) continue;
                std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                f.close();
                if (content.find(raw) == std::string::npos) continue;
                size_t pos = 0;
                while ((pos = content.find(raw, pos)) != std::string::npos) {
                    content.replace(pos, raw.size(), to);
                    pos += to.size();
                }
                std::ofstream out(entry.path());
                out << content;
                out.close();
                count++;
            }
            return engine::Result::success("", "replaced " + std::to_string(count) + " files");
        }

        std::ifstream f(path);
        if (!f) return engine::Result::fileNotFound("", relPath);
        std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        f.close();

        if (content.find(raw) == std::string::npos) return engine::Result::success("", "no match found");

        size_t pos = 0;
        while ((pos = content.find(raw, pos)) != std::string::npos) {
            content.replace(pos, raw.size(), to);
            pos += to.size();
        }
        std::ofstream out(path);
        out << content;
        out.close();
        return engine::Result::success("", engine::toRelativePath(path));
    }
};

static struct ReplaceReg { ReplaceReg() { engine::getDefaultRegister().registerCommand("replace", std::make_shared<ReplaceCommand>()); } } _replace_reg;
} }