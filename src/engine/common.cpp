#include "engine/common.h"

namespace lep {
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

// isValidSentry 与 Go 版 engine.isValidSentry 对齐：2~32 位
bool isValidSentry(const std::string& sentry) { return isValidToken(sentry, 2, 32); }

} // namespace engine
} // namespace lep