#pragma once

#include <string>
#include <map>
#include <optional>

namespace lep {
namespace engine {

// 指令参数容器
class Params {
public:
    std::string mainParam;
    std::map<std::string, std::string> items;
    std::map<std::string, std::string> blocks;

    // 获取单行参数，自动检查 items 和 blocks
    std::optional<std::string> get(const std::string& key) const;
    
    // 获取单行参数字符串，不存在返回空
    std::string getString(const std::string& key) const;
    
    // 获取整数参数，不存在返回0
    int getInt(const std::string& key) const;
    
    // 检查参数是否存在
    bool has(const std::string& key) const;
};

} // namespace engine
} // namespace lep