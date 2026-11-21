#pragma once
#include <string>

namespace ws_api {
    std::string list();
    std::string send_to(const std::string& requestBody);

    // execute 对请求体中的 content 做 LEP 预检与执行，
    // 结果按 output_format 序列化后放入返回 JSON 的 content 字段。
    std::string execute(const std::string& requestBody);
}