#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>

namespace fs = std::filesystem;

namespace lep {
namespace commands {

class TreeCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) relPath = "./";

        std::string args = params.getString("args");
        bool showAll = (args.find('a') != std::string::npos);

        // 批量多目录
        if (relPath.find('\n') != std::string::npos)
            return treeMultiple(relPath, showAll);

        return treeSingle(relPath, showAll);
    }

private:
    engine::Result treeSingle(const std::string& relPath, bool showAll) {
        std::string path = engine::resolvePath(relPath);
        std::error_code ec;
        if (!fs::exists(path, ec))
            return engine::Result::fileNotFound("", relPath);

        std::vector<std::string> lines;
        lines.push_back(fs::path(relPath).filename().string()); // 根目录名称
        buildTree(path, "", lines, showAll);
        return engine::Result::success("", joinLines(lines));
    }

    engine::Result treeMultiple(const std::string& paths, bool showAll) {
        std::istringstream iss(paths);
        std::string line;
        std::vector<std::string> blocks;
        bool first = true;
        while (std::getline(iss, line)) {
            size_t f = line.find_first_not_of(" \t\r\n");
            if (f == std::string::npos) continue;
            line = line.substr(f, line.find_last_not_of(" \t\r\n") - f + 1);
            if (line.empty()) continue;
            if (!first) blocks.push_back("");
            first = false;
            blocks.push_back("--- " + line + " ---");
            std::string path = engine::resolvePath(line);
            if (!fs::exists(path)) {
                blocks.push_back("tree: invalid path: " + line);
                continue;
            }
            std::vector<std::string> treeLines;
            treeLines.push_back(fs::path(line).filename().string());
            buildTree(path, "", treeLines, showAll);
            blocks.push_back(joinLines(treeLines));
        }
        if (blocks.empty()) return engine::Result::success("", "no directories to show");
        return engine::Result::success("", joinLines(blocks));
    }

    void buildTree(const std::string& dir, const std::string& prefix,
                   std::vector<std::string>& lines, bool showAll) {
        std::vector<fs::directory_entry> entries;
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            entries.push_back(entry);
        }
        // 按名称排序
        std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
            return a.path().filename().string() < b.path().filename().string();
        });

        size_t count = entries.size();
        size_t idx = 0;
        for (const auto& entry : entries) {
            std::string name = entry.path().filename().string();
            // 隐藏文件过滤
            if (!showAll && !name.empty() && name[0] == '.') {
                idx++;
                continue;
            }
            bool isLast = (idx == count - 1);
            std::string connector = isLast ? "└── " : "├── ";
            std::string newPrefix = prefix + (isLast ? "    " : "│   ");

            if (entry.is_directory()) {
                name += "/";
                lines.push_back(prefix + connector + name);
                buildTree(entry.path().string(), newPrefix, lines, showAll);
            } else {
                lines.push_back(prefix + connector + name);
            }
            idx++;
        }
    }

    std::string joinLines(const std::vector<std::string>& lines) {
        std::ostringstream oss;
        for (size_t i = 0; i < lines.size(); i++) {
            if (i > 0) oss << "\n";
            oss << lines[i];
        }
        return oss.str();
    }
};

static struct TreeRegistrar {
    TreeRegistrar() { engine::getDefaultRegister().registerCommand("tree", std::make_shared<TreeCommand>()); }
} _tree_reg;

} // namespace commands
} // namespace lep