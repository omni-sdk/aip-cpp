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
        return s.find('\n') != std::string::npos;
    }
    return false;
}

void Marshal::marshalValue(std::ostringstream& buf, const std::any& val) {
    if (!val.has_value()) { buf << "null"; return; }
    if (val.type() == typeid(std::string)) {
        buf << std::any_cast<const std::string&>(val);
    } else if (val.type() == typeid(int)) {
        buf << std::any_cast<int>(val);
    } else if (val.type() == typeid(double)) {
        buf << std::any_cast<double>(val);
    } else if (val.type() == typeid(bool)) {
        buf << (std::any_cast<bool>(val) ? "true" : "false");
    } else if (val.type() == typeid(const char*)) {
        buf << std::any_cast<const char*>(val);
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

std::string Marshal::marshal(const std::any& value) {
    std::ostringstream buf;
    if (value.type() == typeid(std::vector<Result>)) {
        const auto& results = std::any_cast<const std::vector<Result>&>(value);
        for (const auto& r : results) {
            std::map<std::string, std::any> m;
            m["id"] = r.id;
            m["code"] = r.code;
            m["text"] = r.text;
            if (r.data.has_value()) m["data"] = r.data;
            if (r.truncated) {
                m["truncated"] = std::string("true");
                if (r.read_bytes) m["read"] = *r.read_bytes;
                if (r.total_bytes) m["total"] = *r.total_bytes;
            }
            marshalMap(buf, m);
            buf << "\n";
        }
    } else if (value.type() == typeid(Result)) {
        const auto& r = std::any_cast<const Result&>(value);
        std::map<std::string, std::any> m;
        m["id"] = r.id;
        m["code"] = r.code;
        m["text"] = r.text;
        if (r.data.has_value()) m["data"] = r.data;
        marshalMap(buf, m);
    } else {
        marshalValue(buf, value);
    }
    return buf.str();
}

std::string marshal(const std::any& value) { return Marshal::marshal(value); }

} // namespace engine
} // namespace aip