#pragma once

#include <map>
#include <string>
#include <vector>

#include "result.h"
#include "params.h"

namespace lep {
namespace engine {

// parsedCommand 一条指令的完整解析结果。
struct ParsedCommand {
    std::string cmdName;
    std::string id;
    bool isQuery = false;
    std::string mainSentry;
    std::string mainPath;
    std::string mainContent;
    int mainEnd = -1;
    std::map<std::string, std::string> blocks;
    std::map<std::string, std::string> items;
    int endLine = 0;
};

// 完整解析一条指令，成功返回 true 并填充 pc；
// 失败返回 false 并填充 err（err.id 可能为 parse_error）。
bool parseFullCommand(const std::vector<std::string>& lines, int start,
                      ParsedCommand& pc, Result& err, int& nextIdx);

} // namespace engine
} // namespace lep