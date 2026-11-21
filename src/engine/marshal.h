#pragma once

#include <string>
#include <sstream>
#include <any>
#include <vector>
#include <map>
#include <type_traits>
#include <optional>

namespace lep {
namespace engine {

struct Result;

// LEP 格式序列化器
class Marshal {
public:
    static std::string marshal(const std::any& value);
    static std::string genHash(int length = 8);
    static void marshalValue(std::ostringstream& buf, const std::any& val);
    static void marshalMap(std::ostringstream& buf, const std::map<std::string, std::any>& m);
    static void marshalField(std::ostringstream& buf, const std::string& key, const std::any& val);
    static bool needsSentinel(const std::any& val);
};

std::string marshal(const std::any& value);

} // namespace engine
} // namespace lep