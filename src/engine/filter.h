#pragma once

#include <memory>
#include <string>

#include "params.h"

namespace aip {
namespace engine {

// CommandFilter 指令过滤器接口。
// 在每条指令执行前调用，可以修改参数、跳过指令。
// 返回 nullptr 表示该指令应被跳过（不执行）。
// 返回修改后的 Params 表示继续执行。
class CommandFilter {
public:
    virtual ~CommandFilter() = default;
    virtual std::shared_ptr<Params> filter(const std::string& cmdName,
                                           const std::string& id,
                                           const Params& params) = 0;
};

// 设置全局指令过滤器，传入 nullptr 则清除。
void setFilter(std::shared_ptr<CommandFilter> f);

// 获取当前已注册的过滤器。
std::shared_ptr<CommandFilter> getFilter();

} // namespace engine
} // namespace aip