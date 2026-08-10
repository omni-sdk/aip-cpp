#include "engine/common.h"

namespace aip {
namespace engine {

bool isValidToken(const std::string& s, int minLen, int maxLen) {
    if ((int)s.size() < minLen || (int)s.size() > maxLen) return false;
    for (char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_'))
            return false;
    }
    return true;
}

bool isValidID(const std::string& id) { return isValidToken(id, 2, 32); }
bool isValidHash(const std::string& hash) { return isValidToken(hash, 4, 32); }

} // namespace engine
} // namespace aip