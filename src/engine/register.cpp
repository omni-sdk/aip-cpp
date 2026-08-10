#include "engine/register.h"
#include "engine/common.h"
#include <algorithm>
#include <regex>

namespace aip {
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

bool isCommandHeader(const std::string& line) {
    if (line.empty()) return false;
    static std::regex pattern(R"(^([a-zA-Z][a-zA-Z0-9_-]*\.)?[a-zA-Z][a-zA-Z0-9_-]*#[a-zA-Z0-9_-]{2,32}(:([^#]*)|@[a-zA-Z0-9_-]{4,32}:\S*)$)");
    return std::regex_match(line, pattern);
}

bool parseHeader(const std::string& line, std::string& cmdName, std::string& id,
                 std::string& mainPath, std::string& mainHash) {
    auto hashIdx = line.find('#');
    if (hashIdx == std::string::npos) return false;
    cmdName = line.substr(0, hashIdx);
    std::string remaining = line.substr(hashIdx + 1);

    auto atIdx = remaining.find('@');
    auto colonIdx = remaining.find(':');

    if (atIdx != std::string::npos && (colonIdx == std::string::npos || atIdx < colonIdx)) {
        id = remaining.substr(0, atIdx);
        mainHash = remaining.substr(atIdx + 1, colonIdx - (atIdx + 1));
        mainPath = "";
    } else if (colonIdx != std::string::npos) {
        id = remaining.substr(0, colonIdx);
        mainPath = remaining.substr(colonIdx + 1);
        mainHash = "";
    } else {
        return false;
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
} // namespace aip