#include "engine/executor.h"
#include "engine/common.h"
#include "engine/inspect.h"
#include "engine/metaprovider.h"
#include "engine/monitor.h"
#include "engine/filter.h"
#include "configure/configure.h"
#include "logger/logger.h"
#include <sstream>

namespace aip {
namespace engine {

namespace {

std::vector<std::string> splitLines(const std::string& input) {
    std::vector<std::string> lines;
    std::istringstream stream(input);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

} // namespace

std::vector<Result> Executor::execute(const std::string& input) {
    std::vector<Result> results;
    std::vector<std::string> lines = splitLines(input);

    std::string mode = configure::getString("mode");
    if (mode.empty()) mode = "single";
    std::string onError = configure::getString("on_error");
    if (onError.empty()) onError = "stop";

    int i = 0;
    while (i < static_cast<int>(lines.size())) {
        std::string trimmed = trimSpace(lines[i]);
        if (trimmed.empty()) { ++i; continue; }
        if (!isCommandHeader(trimmed)) {
            logger::Warn("executor: non-header line skipped: %s", trimmed.c_str());
            ++i;
            continue;
        }

        ParsedCommand pc;
        Result parseErr;
        int nextIdx = i + 1;
        if (!parseFullCommand(lines, i, pc, parseErr, nextIdx)) {
            notifyStatus(parseErr.id, parseErr.cmd, StateInspectFailed, parseErr.text);
            if (nextIdx <= i) nextIdx = i + 1;
            results.push_back(parseErr);
            i = nextIdx;
            if (mode == "single") break;
            continue;
        }

        Result res;
        if (pc.isQuery) {
            res = executeQuery(pc.cmdName, pc.id);
        } else {
            Params params;
            params.mainParam = pc.mainSentry.empty() ? pc.mainPath : pc.mainContent;
            params.items = pc.items;
            params.blocks = pc.blocks;
            res = executeOneCommand(pc.cmdName, pc.id, params);
        }

        if (!res.simplex) results.push_back(res);

        if (mode == "single") break;
        if (res.code != "20" && onError == "stop") {
            appendSkippedResults(results, lines, pc.endLine);
            break;
        }
        i = pc.endLine;
    }
    return results;
}

Result Executor::executeQuery(const std::string& cmdName, const std::string& id) {
    auto cmd = reg_->get(cmdName);
    if (!cmd) {
        notifyStatus(id, cmdName, StateNotFound, "command not found: " + cmdName);
        Result r = Result::error(id, "command not found: " + cmdName, "41");
        r.cmd = cmdName;
        return r;
    }
    auto meta = std::dynamic_pointer_cast<MetaProvider>(cmd);
    if (meta) {
        notifyStatus(id, cmdName, StateInspectPassed, "query ok");
        Result r = Result::success(id, meta->getMeta());
        r.cmd = cmdName;
        return r;
    }
    notifyStatus(id, cmdName, StateInspectPassed, "query ok, no meta");
    Result r = Result::success(id, "指令 " + cmdName + " 未提供内置说明");
    r.cmd = cmdName;
    return r;
}

Result Executor::executeOneCommand(const std::string& cmdName, const std::string& id, const Params& params) {
    if (!reg_->isCommandAllowed(cmdName)) {
        notifyStatus(id, cmdName, StateNotAllowed, "command not allowed: " + cmdName);
        Result r = Result::error(id, "command not allowed: " + cmdName, "45");
        r.cmd = cmdName;
        return r;
    }

    auto cmd = reg_->get(cmdName);
    if (!cmd) {
        notifyStatus(id, cmdName, StateNotFound, "command not found: " + cmdName);
        Result r = Result::error(id, "command not found: " + cmdName, "41");
        r.cmd = cmdName;
        return r;
    }

    Params filtered = params;
    auto filter = getFilter();
    if (filter) {
        auto filteredPtr = filter->filter(cmdName, id, params);
        if (!filteredPtr) {
            notifyStatus(id, cmdName, StateFiltered, "filtered: command skipped by filter");
            Result r = Result::error(id, "filtered: command skipped by filter", "19");
            r.cmd = cmdName;
            r.data = cmdName;
            return r;
        }
        filtered = *filteredPtr;
    }

    notifyStatus(id, cmdName, StateRunning, "");
    Result res = cmd->execute(filtered);
    res.cmd = cmdName;
    res.id = id;
    notifyStatus(id, cmdName, resultCodeToState(res.code), res.text);
    return res;
}

void Executor::appendSkippedResults(std::vector<Result>& results,
                                    const std::vector<std::string>& lines, int startIdx) {
    for (int j = startIdx; j < static_cast<int>(lines.size()); ++j) {
        std::string trimmed = trimSpace(lines[j]);
        if (trimmed.empty()) continue;
        if (!isCommandHeader(trimmed)) continue;
        std::string cmdRaw, id, mainPath, mainHash;
        if (parseHeader(trimmed, cmdRaw, id, mainPath, mainHash)) {
            Result r = Result::error(id, "skipped due to previous error", "40");
            r.cmd = stripNamespace(cmdRaw);
            results.push_back(r);
        }
    }
}

Result Executor::executeSingle(const std::string& input) {
    auto res = execute(input);
    if (!res.empty()) return res[0];
    return Result::error("unknown", "unexpected execution result");
}

std::vector<Result> Executor::inspect(const std::string& input) {
    std::vector<Result> results;
    std::vector<std::string> lines = splitLines(input);

    int i = 0;
    while (i < static_cast<int>(lines.size())) {
        std::string trimmed = trimSpace(lines[i]);
        if (trimmed.empty()) { ++i; continue; }
        if (!isCommandHeader(trimmed)) { ++i; continue; }

        ParsedCommand pc;
        Result parseErr;
        int nextIdx = i + 1;
        if (!parseFullCommand(lines, i, pc, parseErr, nextIdx)) {
            notifyStatus(parseErr.id, parseErr.cmd, StateInspectFailed, parseErr.text);
            // 尝试从头部取回合法 id，便于调用方定位
            std::string cmdRaw, id, mp, mh;
            if (parseHeader(trimmed, cmdRaw, id, mp, mh) && !id.empty() && isValidID(id)) {
                parseErr.id = id;
            } else {
                parseErr.id = "parse_error";
            }
            results.push_back(parseErr);
            i = nextIdx;
            continue;
        }

        notifyStatus(pc.id, pc.cmdName, StateInspectStarted, "");

        if (!reg_->has(pc.cmdName)) {
            notifyStatus(pc.id, pc.cmdName, StateNotFound, "command not found: " + pc.cmdName);
            Result r = Result::error(pc.id, "command not found: " + pc.cmdName, "41");
            r.cmd = pc.cmdName;
            results.push_back(r);
            i = pc.endLine;
            continue;
        }

        // 查询语法不检查白名单
        if (!pc.isQuery && !reg_->isCommandAllowed(pc.cmdName)) {
            notifyStatus(pc.id, pc.cmdName, StateNotAllowed, "command not allowed: " + pc.cmdName);
            Result r = Result::error(pc.id, "command not allowed: " + pc.cmdName, "45");
            r.cmd = pc.cmdName;
            results.push_back(r);
            i = pc.endLine;
            continue;
        }

        notifyStatus(pc.id, pc.cmdName, StateInspectPassed, "ok");
        Result r = Result::success(pc.id);
        r.text = "ok";
        r.cmd = pc.cmdName;
        results.push_back(r);
        i = pc.endLine;
    }
    return results;
}

} // namespace engine
} // namespace aip