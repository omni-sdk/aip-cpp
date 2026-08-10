#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <fstream>
#include <sstream>
#include <vector>

namespace aip {
namespace commands {

class InsertCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string relPath = params.mainParam;
        if (relPath.empty()) return engine::Result::error("", "insert: missing path");
        std::string content = params.getString("text");
        std::string linesParam = params.getString("lines");
        std::string path = engine::resolvePath(relPath);
        std::ifstream f(path);
        std::vector<std::string> lines;
        std::string line;
        while (std::getline(f, line)) lines.push_back(line);
        f.close();

        int targetLine = 0;
        char sign = '+';
        if (!linesParam.empty()) {
            sign = linesParam[0];
            targetLine = std::stoi(linesParam.substr(1));
        }
        if (targetLine > (int)lines.size()) targetLine = lines.size();
        if (sign == '+') lines.insert(lines.begin() + targetLine, content);
        else lines.insert(lines.begin() + targetLine - 1, content);

        std::ofstream out(path);
        for (size_t i = 0; i < lines.size(); ++i) {
            if (i > 0) out << "\n";
            out << lines[i];
        }
        out.close();
        return engine::Result::success("", engine::toRelativePath(path));
    }
};

static struct InsertRegistrar {
    InsertRegistrar() { engine::getDefaultRegister().registerCommand("insert", std::make_shared<InsertCommand>()); }
} _insert_reg;

} // namespace commands
} // namespace aip