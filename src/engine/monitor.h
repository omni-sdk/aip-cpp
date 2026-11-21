#pragma once

#include <memory>
#include <string>

namespace lep {
namespace engine {

// MonitorEvent 状态事件，用于向外部报告指令生命周期状态。
struct MonitorEvent {
    std::string id;
    std::string cmd;
    std::string state;
    std::string text;
};

// StatusListener 状态监听接口。
class StatusListener {
public:
    virtual ~StatusListener() = default;
    virtual void onStatus(const MonitorEvent& event) = 0;
};

// 设置全局状态监听器，传入 nullptr 则清除。
void setStatusListener(std::shared_ptr<StatusListener> listener);

// 获取当前已注册的状态监听器。
std::shared_ptr<StatusListener> getStatusListener();

// 状态通知内部函数，由执行器调用。
void notifyStatus(const std::string& id, const std::string& cmd,
                  const std::string& state, const std::string& text);

// 状态枚举常量（与 Go 版 engine/monitor.go 保持一致）
extern const char* const StateInspectStarted;
extern const char* const StateInspectPassed;
extern const char* const StateInspectFailed;
extern const char* const StateRunning;
extern const char* const StateSuccess;
extern const char* const StateAccepted;
extern const char* const StateFiltered;
extern const char* const StateFailed;
extern const char* const StateNotFound;
extern const char* const StateNotAllowed;
extern const char* const StateTimeout;
extern const char* const StateSkipped;

// 将 Result.Code 映射为状态字符串。
std::string resultCodeToState(const std::string& code);

} // namespace engine
} // namespace lep