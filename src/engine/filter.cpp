#include "engine/filter.h"

#include <mutex>

namespace aip {
namespace engine {

namespace {
std::mutex g_filterMu;
std::shared_ptr<CommandFilter> g_filter;
}

void setFilter(std::shared_ptr<CommandFilter> f) {
    std::lock_guard<std::mutex> lock(g_filterMu);
    g_filter = std::move(f);
}

std::shared_ptr<CommandFilter> getFilter() {
    std::lock_guard<std::mutex> lock(g_filterMu);
    return g_filter;
}

} // namespace engine
} // namespace aip