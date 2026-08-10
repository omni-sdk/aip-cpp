#pragma once

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <functional>
#include "params.h"
#include "result.h"

namespace aip {
namespace engine {

// 指令执行接口
class Command {
public:
    virtual ~Command() = default;
    virtual Result execute(const Params& params) = 0;
};

// 指令注册器，管理指令的注册、查找、白名单
class Register {
public:
    Register() = default;

    // 注册指令，如果已存在则覆盖
    void registerCommand(const std::string& name, std::shared_ptr<Command> cmd);

    // 移除指令
    void unregisterCommand(const std::string& name);

    // 移除所有指令
    int removeAll();

    // 获取指令
    std::shared_ptr<Command> get(const std::string& name) const;

    // 检查是否存在
    bool has(const std::string& name) const;

    // 列出所有指令名
    std::vector<std::string> list() const;

    // 白名单控制
    void setAllowedCommands(const std::vector<std::string>& cmds);
    bool isCommandAllowed(const std::string& name) const;

private:
    mutable std::recursive_mutex mutex_;
    std::map<std::string, std::shared_ptr<Command>> commands_;
    std::map<std::string, bool> allowedCommands_;  // 空表示允许所有
};

// 解析器辅助函数
bool isCommandHeader(const std::string& line);
bool parseHeader(const std::string& line, std::string& cmdName, std::string& id,
                 std::string& mainPath, std::string& mainHash);

// 解析单条指令的参数
Params parseOneCommand(const std::vector<std::string>& lines, int start, int& nextIdx);

} // namespace engine
} // namespace aip