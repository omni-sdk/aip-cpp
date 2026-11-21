#include "engine/register.h"
#include "engine/common.h"
#include <algorithm>
#include <regex>

namespace lep {
namespace engine {

void Register::registerCommand(const std::string& name, std::shared_ptr<Command> cmd) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    commands_[name] = cmd;
}

void Register::unregisterCommand(const std::string& name) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    commands_.erase(name);
}

int Register::removeAll() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    int count = static_cast<int>(commands_.size());
    commands_.clear();
    return count;
}

std::shared_ptr<Command> Register::get(const std::string& name) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto it = commands_.find(name);
    if (it != commands_.end()) {
        return it->second;
    }
    return nullptr;
}

bool Register::has(const std::string& name) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    return commands_.find(name) != commands_.end();
}

std::vector<std::string> Register::list() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::vector<std::string> names;
    for (const auto& [name, _] : commands_) {
        names.push_back(name);
    }
    return names;
}

void Register::setAllowedCommands(const std::vector<std::string>& cmds) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    allowedCommands_.clear();
    for (const auto& c : cmds) {
        allowedCommands_[c] = true;
    }
}

bool Register::isCommandAllowed(const std::string& name) const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (allowedCommands_.empty()) return true;
    return allowedCommands_.find(name) != allowedCommands_.end();
}

std::string stripNamespace(const std::string& cmdRaw) {
    auto dotIdx = cmdRaw.rfind('.');
    if (dotIdx != std::string::npos) return cmdRaw.substr(dotIdx + 1);
    return cmdRaw;
}

// commandHeaderPattern 严格匹配指令头格式的正则表达式
// 规则：必须从行首开始，格式为 [namespace.]command#id[:主参数|@sentry:|?]
// 主参数允许包含任意字符（含 # 与空格），与 Go 版 (.*) 对齐。
// id 长度放宽到 1 位，目的是让非法 id 行进入解析流程并返回明确错误，
// 实际合法性由 isValidID 严格校验。
// sentry 长度 2~32，与 Go 版 isValidSentry 一致。
bool isCommandHeader(const std::string& line) {
    if (line.empty()) return false;
    static const std::regex pattern(
        R"(^([a-zA-Z][a-zA-Z0-9_-]*\.)?[a-zA-Z][a-zA-Z0-9_-]*#[a-zA-Z0-9_-]{1,32}(:.*|@[a-zA-Z0-9_-]{2,32}:|\?)$)");
    return std::regex_match(line, pattern);
}

// isQueryHeader 判断一行是否为查询语法（cmd#id?），即末尾为 ? 且无 : 或 @。
bool isQueryHeader(const std::string& line) {
    if (line.empty() || line.back() != '?') return false;
    auto hashIdx = line.find('#');
    if (hashIdx == std::string::npos) return false;
    std::string remaining = line.substr(hashIdx + 1);
    std::string trimmed = remaining.substr(0, remaining.size() - 1); // 去掉末尾 ?
    if (trimmed.find(':') != std::string::npos) return false;
    if (trimmed.find('@') != std::string::npos) return false;
    return true;
}

bool parseHeader(const std::string& line, std::string& cmdName, std::string& id,
                 std::string& mainPath, std::string& mainHash) {
    auto hashIdx = line.find('#');
    if (hashIdx == std::string::npos) return false;
    cmdName = line.substr(0, hashIdx);
    // trim cmdName
    {
        auto f = cmdName.find_first_not_of(" \t");
        auto l = cmdName.find_last_not_of(" \t");
        if (f == std::string::npos) { cmdName.clear(); }
        else { cmdName = cmdName.substr(f, l - f + 1); }
    }
    if (cmdName.empty()) return false;

    std::string remaining = line.substr(hashIdx + 1);
    auto atIdx = remaining.find('@');
    auto colonIdx = remaining.find(':');

    if (atIdx != std::string::npos && (colonIdx == std::string::npos || atIdx < colonIdx)) {
        // 哨兵模式：id@sentry:主参数多行
        id = remaining.substr(0, atIdx);
        if (colonIdx == std::string::npos) return false;
        mainHash = remaining.substr(atIdx + 1, colonIdx - (atIdx + 1));
        mainPath = "";
        if (id.empty()) return false;
        if (mainHash.empty()) return false;
    } else if (colonIdx != std::string::npos) {
        // 单行模式：id:主参数（主参数可含 ?，# 等任意字符）
        id = remaining.substr(0, colonIdx);
        mainPath = remaining.substr(colonIdx + 1);
        mainHash = "";
        if (id.empty()) return false;
    } else if (!remaining.empty() && remaining.back() == '?') {
        // 查询语法：cmd#id?
        id = remaining.substr(0, remaining.size() - 1);
        mainPath = "";
        mainHash = "";
        if (id.empty()) return false;
    } else {
        return false;
    }

    // trim id
    {
        auto f = id.find_first_not_of(" \t");
        auto l = id.find_last_not_of(" \t");
        if (f == std::string::npos) { id.clear(); }
        else { id = id.substr(f, l - f + 1); }
    }
    // trim mainHash
    if (!mainHash.empty()) {
        auto f = mainHash.find_first_not_of(" \t");
        auto l = mainHash.find_last_not_of(" \t");
        if (f == std::string::npos) { mainHash.clear(); }
        else { mainHash = mainHash.substr(f, l - f + 1); }
    }
    // trim mainPath
    if (!mainPath.empty()) {
        auto f = mainPath.find_first_not_of(" \t");
        auto l = mainPath.find_last_not_of(" \t");
        if (f == std::string::npos) { mainPath.clear(); }
        else { mainPath = mainPath.substr(f, l - f + 1); }
    }
    return true;
}

Params parseOneCommand(const std::vector<std::string>& lines, int start, int& nextIdx) {
    Params params;
    int i = start;
    while (i < static_cast<int>(lines.size())) {
        std::string line = lines[i];
        // trim
        size_t first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) {
            ++i;
            continue;
        }
        size_t last = line.find_last_not_of(" \t\r\n");
        line = line.substr(first, last - first + 1);

        if (line.empty()) {
            ++i;
            continue;
        }
        if (isCommandHeader(line)) {
            break;
        }

        // 哨兵参数 param@hash:
        auto atIdx = line.find('@');
        if (atIdx != std::string::npos) {
            std::string paramName = line.substr(0, atIdx);
            std::string rest = line.substr(atIdx + 1);
            auto colonIdx = rest.find(':');
            if (colonIdx != std::string::npos && !paramName.empty()) {
                std::string hash = rest.substr(0, colonIdx);
                ++i; // 下一行开始为内容
                std::string content;
                bool closed = false;
                while (i < static_cast<int>(lines.size())) {
                    std::string trimmed = lines[i];
                    size_t tfirst = trimmed.find_first_not_of(" \t\r\n");
                    if (tfirst != std::string::npos) {
                        size_t tlast = trimmed.find_last_not_of(" \t\r\n");
                        trimmed = trimmed.substr(tfirst, tlast - tfirst + 1);
                    } else {
                        trimmed.clear();
                    }
                    if (trimmed == hash) {
                        closed = true;
                        ++i; // 跳过闭合行
                        break;
                    }
                    if (!content.empty()) content += "\n";
                    content += lines[i];
                    ++i;
                }
                if (closed) {
                    params.blocks[paramName] = content;
                }
                continue;
            }
        }

        // 单行参数 key:value
        auto colonIdx = line.find(':');
        if (colonIdx != std::string::npos) {
            std::string paramName = line.substr(0, colonIdx);
            std::string paramValue = line.substr(colonIdx + 1);
            // trim
            if (!paramName.empty()) {
                size_t pfirst = paramName.find_first_not_of(" \t");
                if (pfirst != std::string::npos) paramName = paramName.substr(pfirst);
                size_t vlast = paramValue.find_last_not_of(" \t");
                if (vlast != std::string::npos) paramValue = paramValue.substr(0, vlast + 1);
                params.items[paramName] = paramValue;
            }
        }
        ++i;
    }
    nextIdx = i;
    return params;
}

} // namespace engine
} // namespace lep