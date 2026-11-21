#pragma once

#include <string>
#include <any>
#include <optional>
#include <cstdint>

namespace lep {
namespace engine {

// LEP 统一结果结构
struct Result {
    std::string cmd;    // 指令名，非空时序列化输出（对齐 Go 版 Cmd omitempty）
    std::string id;
    std::string code;   // "20"成功, "21"截断, "40"通用错误, "41"指令未找到, "42"文件不存在, "45"沙盒限制, "50"超时等
    std::string text;
    std::any data;
    bool truncated = false;
    std::optional<int> read_bytes;
    std::optional<int> total_bytes;

    // Simplex 单工模式：true 表示只发送、不接收返回结果，
    // 该结果不进入结果集，调用方无感知。不参与序列化。
    bool simplex = false;

    // 工厂方法
    static Result success(const std::string& id, std::any data = {});
    static Result error(const std::string& id, const std::string& text, const std::string& code = "40");
    static Result fileNotFound(const std::string& id, const std::string& path);
    static Result commandNotFound(const std::string& id, const std::string& cmdName);
};

} // namespace engine
} // namespace lep