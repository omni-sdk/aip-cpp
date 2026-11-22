#pragma once

#include <string>

namespace aip {
namespace engine {

// MetaProvider 提供指令的使用说明。
// 指令实现此接口后，可通过 cmd#id? 查询其内置说明。
class MetaProvider {
public:
    virtual ~MetaProvider() = default;
    virtual std::string getMeta() const = 0;
};

} // namespace engine
} // namespace aip