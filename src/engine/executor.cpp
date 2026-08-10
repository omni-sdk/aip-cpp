#include "engine/executor.h"
#include "engine/common.h"
#include "configure/configure.h"
#include "logger/logger.h"
#include <sstream>

namespace aip {
namespace engine {

std::vector<Result> Executor::execute(const std::string& input) {
    std::vector<Result> results;
    std::istringstream stream(input);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(stream, line)) lines.push_back(line);

    std::string mode = configure::getString("mode");
    if (mode.empty()) mode = "single";
    std::string onError = configure::getString("on_error");
    if (onError.empty()) onError = "stop";

    int i = 0;
    while (i < static_cast<int>(lines.size())) {
        size_t first = lines[i].find_first_not_of(" \t\r\n");
        if (first == std::string::npos) { ++i; continue; }
        std::string trimmed = lines[i].substr(first);
        if (!isCommandHeader(trimmed)) {
            logger::Warn("executor: non-header line skipped: %s", trimmed.c_str());
            ++i; continue;
        }
        std::string cmdName, id, mainPath, mainHash;
        if (!parseHeader(trimmed, cmdName, id, mainPath, mainHash)) {
            logger::Warn("executor: header parse failed at line %d", i+1);
            ++i; continue;
        }
        int paramStart = i + 1;
        Params params;

        if (!mainHash.empty()) {
            int endIdx = -1;
            for (int j = paramStart; j < static_cast<int>(lines.size()); ++j) {
                std::string inner = lines[j];
                size_t innerFirst = inner.find_first_not_of(" \t\r\n");
                if (innerFirst == std::string::npos) inner = "";
                else inner = inner.substr(innerFirst, inner.find_last_not_of(" \t\r\n") - innerFirst + 1);
                if (inner == mainHash) { endIdx = j; break; }
            }
            if (endIdx != -1) {
                std::ostringstream oss;
                for (int j = paramStart; j < endIdx; ++j) {
                    if (j > paramStart) oss << "\n";
                    oss << lines[j];
                }
                int nextIdx;
                params = parseOneCommand(lines, endIdx + 1, nextIdx);
                params.mainParam = oss.str();
                Result res = executeOneCommand(cmdName, id, params);
                results.push_back(res);
                if (res.code != "20" && onError == "stop" && mode == "multi") {
                    appendSkippedResults(results, lines, nextIdx);
                    break;
                }
                if (mode == "single") break;
                i = nextIdx;
                continue;
            }
            ++i; continue;
        }

        int nextIdx;
        params = parseOneCommand(lines, paramStart, nextIdx);
        params.mainParam = mainPath;
        Result res = executeOneCommand(cmdName, id, params);
        results.push_back(res);
        if (res.code != "20" && onError == "stop" && mode == "multi") {
            appendSkippedResults(results, lines, nextIdx);
            break;
        }
        if (mode == "single") break;
        i = nextIdx;
    }
    return results;
}

Result Executor::executeOneCommand(const std::string& cmdName, const std::string& id, const Params& params) {
    if (!reg_->isCommandAllowed(cmdName))
        return Result::error(id, "command not allowed: " + cmdName, "45");
    auto cmd = reg_->get(cmdName);
    if (!cmd)
        return Result::error(id, "command not found: " + cmdName, "41");
    Result res = cmd->execute(params);
    res.id = id;
    return res;
}

void Executor::appendSkippedResults(std::vector<Result>& results, const std::vector<std::string>& lines, int startIdx) {
    for (int j = startIdx; j < static_cast<int>(lines.size()); ++j) {
        size_t first = lines[j].find_first_not_of(" \t\r\n");
        if (first == std::string::npos) continue;
        std::string trimmed = lines[j].substr(first);
        if (isCommandHeader(trimmed)) {
            std::string cmd, id, mp, mh;
            if (parseHeader(trimmed, cmd, id, mp, mh)) {
                results.push_back(Result::error(id, "skipped due to previous error", "40"));
            }
        }
    }
}

Result Executor::executeSingle(const std::string& input) {
    auto res = execute(input);
    if (!res.empty()) return res[0];
    return Result::error("", "no command executed");
}

std::vector<Result> Executor::inspect(const std::string& input) {
    std::vector<Result> results;
    std::istringstream stream(input);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(stream, line)) lines.push_back(line);

    int i = 0;
    while (i < static_cast<int>(lines.size())) {
        size_t first = lines[i].find_first_not_of(" \t\r\n");
        if (first == std::string::npos) { ++i; continue; }
        std::string trimmed = lines[i].substr(first);
        if (!isCommandHeader(trimmed)) { ++i; continue; }
        std::string cmdName, id, mp, mh;
        if (!parseHeader(trimmed, cmdName, id, mp, mh)) {
            results.push_back(Result::error("parse_error", "invalid header", "40"));
            ++i; continue;
        }
        if (!isValidID(id)) {
            results.push_back(Result::error(id, "invalid id", "40"));
            ++i; continue;
        }
        if (!reg_->has(cmdName)) {
            results.push_back(Result::error(id, "command not found: " + cmdName, "41"));
            ++i; continue;
        }
        if (!reg_->isCommandAllowed(cmdName)) {
            results.push_back(Result::error(id, "command not allowed: " + cmdName, "45"));
            ++i; continue;
        }
        results.push_back(Result::success(id));
        ++i;
        while (i < lines.size() && !isCommandHeader(lines[i])) ++i;
    }
    return results;
}

} // namespace engine
} // namespace aip