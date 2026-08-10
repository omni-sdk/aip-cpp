#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <regex>
#include <string>
#include <vector>

namespace aip {
namespace commands {

class FindCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string searchPath = params.mainParam;
        if (searchPath.empty()) searchPath = "./";
        std::string rootDir = engine::resolvePath(searchPath);
        std::string namePattern = params.getString("name");
        std::string textPattern = params.getString("text");

        if (namePattern.empty() && textPattern.empty())
            return engine::Result::error("", "find: missing name or text parameter");
        if (!std::filesystem::exists(rootDir) || !std::filesystem::is_directory(rootDir))
            return engine::Result::error("", "find: path not found or not a directory: " + searchPath);

        std::regex nameRegex, textRegex;
        try {
            if (!namePattern.empty()) nameRegex = std::regex(namePattern, std::regex::icase);
            if (!textPattern.empty()) textRegex = std::regex(textPattern, std::regex::icase);
        } catch (const std::exception& e) {
            return engine::Result::error("", "find: invalid regex pattern");
        }

        std::vector<std::string> results;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(rootDir)) {
            if (!entry.is_regular_file()) continue;
            std::string fname = entry.path().filename().string();

            if (!namePattern.empty() && !std::regex_search(fname, nameRegex)) continue;

            if (!textPattern.empty()) {
                std::ifstream file(entry.path());
                if (!file) continue;
                std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
                if (!std::regex_search(content, textRegex)) continue;
            }

            results.push_back(engine::toRelativePath(entry.path().string()));
        }

        if (results.empty()) return engine::Result::success("", std::string(""));
        std::ostringstream oss;
        for (size_t i = 0; i < results.size(); ++i) {
            if (i > 0) oss << "\n";
            oss << results[i];
        }
        return engine::Result::success("", oss.str());
    }
};

static struct FindReg { FindReg() { engine::getDefaultRegister().registerCommand("find", std::make_shared<FindCommand>()); } } _find_reg;
} }