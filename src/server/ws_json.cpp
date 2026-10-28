#include "ws_json.h"

namespace ws_json {

std::string escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else o += c;
    }
    return o;
}

std::string obj(const std::map<std::string, std::string>& m) {
    std::ostringstream o;
    o << "{";
    bool f = true;
    for (auto& [k, v] : m) {
        if (!f) o << ",";
        o << "\"" << k << "\":\"" << escape(v) << "\"";
        f = false;
    }
    o << "}";
    return o.str();
}

std::map<std::string, std::string> parse(const std::string& s) {
    std::map<std::string, std::string> m;
    size_t p = 0;
    while (p < s.size()) {
        auto ks = s.find('"', p); if (ks == std::string::npos) break;
        auto ke = s.find('"', ks + 1); if (ke == std::string::npos) break;
        std::string k = s.substr(ks + 1, ke - ks - 1);
        p = ke + 1;
        auto c = s.find(':', p); if (c == std::string::npos) break;
        auto vs = s.find('"', c + 1); if (vs == std::string::npos) break;
        auto ve = s.find('"', vs + 1); if (ve == std::string::npos) break;
        m[k] = s.substr(vs + 1, ve - vs - 1);
        p = ve + 1;
    }
    return m;
}

} // namespace ws_json