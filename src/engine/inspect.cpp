#include "engine/inspect.h"

#include <algorithm>

#include "engine/common.h"
#include "engine/register.h"

namespace lep {
namespace engine {

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

} // namespace

bool parseFullCommand(const std::vector<std::string>& lines, int start,
                      ParsedCommand& pc, Result& err, int& nextIdx) {
    if (start < 0 || start >= static_cast<int>(lines.size())) {
        err = Result::error("parse_error", "invalid command header");
        err.code = "40";
        nextIdx = start + 1;
        return false;
    }

    std::string line = trimSpace(lines[start]);
    if (line.empty() || !isCommandHeader(line)) {
        err = Result::error("parse_error",
                            "invalid command header at line " + std::to_string(start + 1));
        err.code = "40";
        nextIdx = start + 1;
        return false;
    }

    bool isQuery = isQueryHeader(line);

    std::string cmdRaw, id, mainPath, mainSentry;
    if (!parseHeader(line, cmdRaw, id, mainPath, mainSentry)) {
        err = Result::error("parse_error",
                            "invalid header at line " + std::to_string(start + 1));
        err.code = "40";
        err.cmd = stripNamespace(cmdRaw);
        nextIdx = start + 1;
        return false;
    }

    std::string cmdName = stripNamespace(cmdRaw);

    if (!isValidID(id)) {
        err = Result::error(id,
                            "invalid transaction id: must be 2-32 alphanumeric characters (a-z, A-Z, 0-9, -, _)");
        err.code = "40";
        err.cmd = cmdName;
        nextIdx = start + 1;
        return false;
    }

    pc = ParsedCommand();
    pc.cmdName = cmdName;
    pc.id = id;
    pc.isQuery = isQuery;
    pc.mainSentry = mainSentry;
    pc.mainPath = mainPath;
    pc.mainEnd = -1;

    // 查询语法 cmd#id?：不解析后续参数行，直接返回。
    if (isQuery) {
        pc.endLine = start + 1;
        nextIdx = start + 1;
        return true;
    }

    int paramStart = start + 1;

    if (!mainSentry.empty()) {
        if (!isValidSentry(mainSentry)) {
            err = Result::error(id,
                                "invalid main sentry: must be 2-32 alphanumeric characters (a-z, A-Z, 0-9, -, _)");
            err.code = "40";
            err.cmd = cmdName;
            nextIdx = start + 1;
            return false;
        }
        int endIdx = -1;
        for (int j = paramStart; j < static_cast<int>(lines.size()); ++j) {
            if (trimSpace(lines[j]) == mainSentry) { endIdx = j; break; }
        }
        if (endIdx == -1) {
            err = Result::error(id, "main sentry block not closed, missing " + mainSentry);
            err.code = "40";
            err.cmd = cmdName;
            nextIdx = start + 1;
            return false;
        }
        pc.mainEnd = endIdx;
        std::string content;
        for (int j = paramStart; j < endIdx; ++j) {
            if (j > paramStart) content += "\n";
            content += lines[j];
        }
        pc.mainContent = content;
        paramStart = endIdx + 1;
    }

    int i = paramStart;
    while (i < static_cast<int>(lines.size())) {
        std::string cur = trimSpace(lines[i]);
        if (cur.empty()) { ++i; continue; }
        if (isCommandHeader(cur)) break;

        auto atIdx = cur.find('@');
        if (atIdx != std::string::npos) {
            std::string paramName = trimSpace(cur.substr(0, atIdx));
            std::string rest = cur.substr(atIdx + 1);
            auto colonIdx = rest.find(':');
            if (colonIdx != std::string::npos && !paramName.empty()) {
                std::string sentry = rest.substr(0, colonIdx);
                if (!isValidSentry(sentry)) {
                    err = Result::error(id,
                                        "invalid sentry for parameter '" + paramName +
                                            "': must be 2-32 alphanumeric characters (a-z, A-Z, 0-9, -, _)");
                    err.code = "40";
                    err.cmd = cmdName;
                    nextIdx = i + 1;
                    return false;
                }
                ++i;
                std::string content;
                bool closed = false;
                bool firstLine = true;
                while (i < static_cast<int>(lines.size())) {
                    if (trimSpace(lines[i]) == sentry) { closed = true; break; }
                    if (!firstLine) content += "\n";
                    content += lines[i];
                    firstLine = false;
                    ++i;
                }
                if (!closed) {
                    err = Result::error(id,
                                        "parameter block '" + paramName +
                                            "' not closed, missing " + sentry);
                    err.code = "40";
                    err.cmd = cmdName;
                    nextIdx = start + 1;
                    return false;
                }
                pc.blocks[paramName] = content;
                ++i;
                continue;
            }
        }

        auto colonIdx = cur.find(':');
        if (colonIdx != std::string::npos) {
            std::string paramName = trimSpace(cur.substr(0, colonIdx));
            std::string paramValue = trimSpace(cur.substr(colonIdx + 1));
            if (!paramName.empty()) pc.items[paramName] = paramValue;
        }
        ++i;
    }
    pc.endLine = i;
    nextIdx = i;
    return true;
}

} // namespace engine
} // namespace lep