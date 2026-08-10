#include "engine/params.h"
#include <cstdlib>

namespace aip {
namespace engine {

std::optional<std::string> Params::get(const std::string& key) const {
    if (auto it = items.find(key); it != items.end()) {
        return it->second;
    }
    if (auto it = blocks.find(key); it != blocks.end()) {
        return it->second;
    }
    return std::nullopt;
}

std::string Params::getString(const std::string& key) const {
    auto val = get(key);
    return val.value_or("");
}

int Params::getInt(const std::string& key) const {
    auto val = get(key);
    if (val) {
        return std::atoi(val->c_str());
    }
    return 0;
}

bool Params::has(const std::string& key) const {
    return get(key).has_value();
}

} // namespace engine
} // namespace aip