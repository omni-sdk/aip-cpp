#include "engine/global.h"
#include "engine/result.h"
#include <string>
#include <map>
#include <sstream>

namespace aip {
namespace commands {

class TaskCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string action = params.mainParam;
        std::string name = params.getString("name");
        std::string detail = params.getString("detail");
        std::string status = params.getString("status");

        if (!name.empty()) {
            tasks_[name] = status.empty() ? "wait" : status;
            return engine::Result::success("", name + " created");
        }

        if (!action.empty()) {
            tasks_.erase(action);
            return engine::Result::success("", action + " destroyed");
        }

        // 列表
        std::ostringstream oss;
        for (const auto& [k, v] : tasks_) oss << k << ":" << v << "\n";
        std::string s = oss.str();
        if (!s.empty()) s.pop_back();
        return engine::Result::success("", s);
    }

private:
    static std::map<std::string, std::string> tasks_;
};

std::map<std::string, std::string> TaskCommand::tasks_;

static struct TaskReg { TaskReg() { engine::getDefaultRegister().registerCommand("task", std::make_shared<TaskCommand>()); } } _task_reg;
} }