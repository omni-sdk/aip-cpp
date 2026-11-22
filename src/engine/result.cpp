#include "engine/result.h"

namespace aip {
namespace engine {

Result Result::success(const std::string& id, std::any data) {
    Result r;
    r.id = id;
    r.code = "20";
    r.text = "success";
    r.data = std::move(data);
    return r;
}

Result Result::error(const std::string& id, const std::string& text, const std::string& code) {
    Result r;
    r.id = id;
    r.code = code;
    r.text = text;
    return r;
}

Result Result::fileNotFound(const std::string& id, const std::string& path) {
    return error(id, "file not found: " + path, "42");
}

Result Result::commandNotFound(const std::string& id, const std::string& cmdName) {
    return error(id, "command not found: " + cmdName, "41");
}

} // namespace engine
} // namespace aip