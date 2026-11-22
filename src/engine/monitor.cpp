#include "engine/monitor.h"

#include <mutex>

namespace aip {
namespace engine {

const char* const StateInspectStarted = "inspect_started";
const char* const StateInspectPassed  = "inspect_passed";
const char* const StateInspectFailed  = "inspect_failed";
const char* const StateRunning        = "running";
const char* const StateSuccess        = "success";
const char* const StateAccepted       = "accepted";
const char* const StateFiltered       = "filtered";
const char* const StateFailed         = "failed";
const char* const StateNotFound       = "not_found";
const char* const StateNotAllowed     = "not_allowed";
const char* const StateTimeout        = "timeout";
const char* const StateSkipped        = "skipped";

namespace {
std::mutex g_listenerMu;
std::shared_ptr<StatusListener> g_listener;
}

void setStatusListener(std::shared_ptr<StatusListener> listener) {
    std::lock_guard<std::mutex> lock(g_listenerMu);
    g_listener = std::move(listener);
}

std::shared_ptr<StatusListener> getStatusListener() {
    std::lock_guard<std::mutex> lock(g_listenerMu);
    return g_listener;
}

void notifyStatus(const std::string& id, const std::string& cmd,
                  const std::string& state, const std::string& text) {
    std::shared_ptr<StatusListener> l;
    {
        std::lock_guard<std::mutex> lock(g_listenerMu);
        l = g_listener;
    }
    if (!l) return;
    MonitorEvent ev;
    ev.id = id;
    ev.cmd = cmd;
    ev.state = state;
    ev.text = text;
    l->onStatus(ev);
}

std::string resultCodeToState(const std::string& code) {
    if (code == "10") return StateAccepted;
    if (code == "19") return StateFiltered;
    if (code == "20" || code == "21") return StateSuccess;
    if (code == "41") return StateNotFound;
    if (code == "45") return StateNotAllowed;
    if (code == "50") return StateTimeout;
    return StateFailed;
}

} // namespace engine
} // namespace aip