#include "engine/marshal.h"
#include "engine/result.h"
#include <random>
#include <typeinfo>
#include <sstream>

namespace aip {
namespace engine {

static const char hashChars[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";

std::string Marshal::genHash(int length) {
    thread_local std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<int> dist(0, sizeof(hashChars) - 2);
    std::string result(length, '\0');
    for (int i = 0; i < length; ++i) result[i] = hashChars[dist(rng)];
    return result;
}

bool Marshal::needsSentinel(const std::any& val) {
    if (val.type() == typeid(std::string)) {
        const auto& s = std::any_cast<const std::string&>(val);
        return s.find('\n') != std::string::npos || s.find('\r') != std::string::npos;
    }
    return false;
}

void Marshal::marshalValue(std::ostringstream& buf, const std::any& val) {
    if (!val.has_value()) { buf << "null"; return; }
    if (val.type() == typeid(std::string)) {
        buf << std::any_cast<const std::string&>(val);
    } else if (val.type() == typeid(int)) {
        buf << std::any_cast<int>(val);
    } else if (val.type() == typeid(long)) {
        buf << std::any_cast<long>(val);
    } else if (val.type() == typeid(long long)) {
        buf << std::any_cast<long long>(val);
    } else if (val.type() == typeid(double)) {
        buf << std::any_cast<double>(val);
    } else if (val.type() == typeid(bool)) {
        buf << (std::any_cast<bool>(val) ? "true" : "false");
    } else if (val.type() == typeid(const char*)) {
        buf << std::any_cast<const char*>(val);
    } else if (val.type() == typeid(std::vector<std::string>)) {
        const auto& v = std::any_cast<const std::vector<std::string>&>(val);
        for (size_t i = 0; i < v.size(); ++i) {
            if (i > 0) buf << "\n";
            buf << v[i];
        }
    } else {
        buf << "[unknown]";
    }
}

void Marshal::marshalField(std::ostringstream& buf, const std::string& key, const std::any& val) {
    if (needsSentinel(val)) {
        std::string hash = genHash();
        buf << key << "@" << hash << ":\n";
        std::ostringstream content;
        marshalValue(content, val);
        std::string c = content.str();
        buf << c;
        if (!c.empty() && c.back() != '\n') buf << "\n";
        buf << hash << "\n";
    } else {
        buf << key << ":";
        marshalValue(buf, val);
        buf << "\n";
    }
}

void Marshal::marshalMap(std::ostringstream& buf, const std::map<std::string, std::any>& m) {
    for (const auto& [k, v] : m) marshalField(buf, k, v);
}

// 序列化单条 Result，字段顺序与 Go 版 Result 结构一致：
// cmd(omitempty), id, code, text, data(omitempty), truncated(omitempty), read(omitempty), total(omitempty)
static void marshalOneResult(std::ostringstream& buf, const Result& r) {
    if (!r.cmd.empty()) buf << "cmd:" << r.cmd << "\n";
    buf << "id:" << r.id << "\n";
    buf << "code:" << r.code << "\n";
    buf << "text:" << r.text << "\n";

    if (r.data.has_value()) {
        if (Marshal::needsSentinel(r.data)) {
            std::string hash = Marshal::genHash();
            buf << "data@" << hash << ":\n";
            std::ostringstream content;
            Marshal::marshalValue(content, r.data);
            std::string c = content.str();
            buf << c;
            if (!c.empty() && c.back() != '\n') buf << "\n";
            buf << hash << "\n";
        } else {
            buf << "data:";
            Marshal::marshalValue(buf, r.data);
            buf << "\n";
        }
    }

    if (r.truncated) {
        buf << "truncated:true\n";
        if (r.read_bytes.has_value()) buf << "read:" << *r.read_bytes << "\n";
        if (r.total_bytes.has_value()) buf << "total:" << *r.total_bytes << "\n";
    }
}

std::string Marshal::marshal(const std::any& value) {
    std::ostringstream buf;
    if (value.type() == typeid(std::vector<Result>)) {
        const auto& results = std::any_cast<const std::vector<Result>&>(value);
        for (size_t i = 0; i < results.size(); ++i) {
            if (i > 0) buf << "\n";
            marshalOneResult(buf, results[i]);
        }
    } else if (value.type() == typeid(Result)) {
        const auto& r = std::any_cast<const Result&>(value);
        marshalOneResult(buf, r);
    } else {
        marshalValue(buf, value);
    }
    return buf.str();
}

std::string marshal(const std::any& value) { return Marshal::marshal(value); }

} // namespace engine
} // namespace aip