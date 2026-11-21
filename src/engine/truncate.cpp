#include "engine/truncate.h"
#include <string>
#include <sstream>

namespace lep {
namespace engine {

static int safeUtf8Cut(const std::string& s, int maxBytes) {
    if (maxBytes <= 0) return 0;
    if (maxBytes >= (int)s.size()) return s.size();
    int pos = maxBytes;
    while (pos > 0 && (unsigned char)(s[pos]) >= 0x80 && (unsigned char)(s[pos]) < 0xC0) pos--;
    return pos;
}

std::vector<Result> applyMaxLimit(const std::vector<Result>& results, int maxLimit) {
    if (maxLimit <= 0 || results.empty()) return results;

    std::vector<Result> out = results;
    int totalLen = 0;
    for (size_t i = 0; i < out.size(); ++i) {
        std::string originalData;
        if (out[i].data.has_value() && out[i].data.type() == typeid(std::string))
            originalData = std::any_cast<std::string>(out[i].data);
        int originalLen = originalData.size();

        // 粗略JSON长度估计
        std::ostringstream js;
        js << "{\"id\":\"" << out[i].id << "\",\"code\":\"" << out[i].code << "\",\"text\":\"" << out[i].text << "\"";
        if (!originalData.empty()) js << ",\"data\":\"" << originalData << "\"";
        js << "}";
        int itemLen = js.str().size();

        if (totalLen + itemLen > maxLimit) {
            int remaining = maxLimit - totalLen;
            if (remaining > 0 && !originalData.empty()) {
                // 空data时的开销
                out[i].data = std::string("");
                std::ostringstream emptyJs;
                emptyJs << "{\"id\":\"" << out[i].id << "\",\"code\":\"" << out[i].code << "\",\"text\":\"" << out[i].text << "\",\"data\":\"\"}";
                int overhead = emptyJs.str().size();
                int dataAvail = remaining - overhead;
                if (dataAvail > 0 && dataAvail < originalLen) {
                    int safeLen = safeUtf8Cut(originalData, dataAvail);
                    out[i].data = originalData.substr(0, safeLen);
                    out[i].truncated = true;
                    out[i].read_bytes = safeLen;
                    out[i].total_bytes = originalLen;
                    out[i].text += ", total size limit reached, result partially omitted";
                } else if (dataAvail >= originalLen) {
                    out[i].data = originalData;
                    totalLen += itemLen;
                    continue;
                } else {
                    out[i].data.reset();
                    out[i].truncated = true;
                    out[i].total_bytes = originalLen;
                    out[i].text += ", total size limit reached, result omitted";
                }
            } else if (!originalData.empty()) {
                out[i].data.reset();
                out[i].truncated = true;
                out[i].total_bytes = originalLen;
                out[i].text += ", total size limit reached, result omitted";
            }
            // 后续全部省略
            for (size_t j = i + 1; j < out.size(); ++j) {
                if (out[j].data.has_value() && out[j].data.type() == typeid(std::string)) {
                    out[j].total_bytes = std::any_cast<std::string>(out[j].data).size();
                }
                out[j].data.reset();
                out[j].truncated = true;
                out[j].text += ", total size limit reached, result omitted";
            }
            break;
        }
        totalLen += itemLen;
    }
    return out;
}

} // namespace engine
} // namespace lep