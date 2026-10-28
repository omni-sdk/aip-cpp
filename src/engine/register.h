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

// 判断一行文本是否为合法指令头部
bool isCommandHeader(const std::string& line);

// 判断一行是否为查询语法（cmd#id?），即末尾为 ? 且无 : 或 @。
bool isQueryHeader(const std::string& line);

// 解析指令头部，返回指令名、事务ID、主路径（或主哨兵sentry）。
// 查询语法 cmd#id? 时，mainPath 与 mainHash 均为空。
// 判断顺序：先看 : 和 @，都没有才轮到 ?（避免主参数里的 ? 被误判为查询）。
bool parseHeader(const std::string& line, std::string& cmdName, std::string& id,
                 std::string& mainPath, std::string& mainHash);

// 解析单条指令的参数
Params parseOneCommand(const std::vector<std::string>& lines, int start, int& nextIdx);

// 去掉命令名中的命名空间前缀，仅保留最后一段。
std::string stripNamespace(const std::string& cmdRaw);

} // namespace engine
} // namespace aip