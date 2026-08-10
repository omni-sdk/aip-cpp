#include "engine/global.h"
#include "engine/result.h"
#include <cstdlib>
#include <string>

namespace aip {
namespace commands {

class SysPowerCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string action = params.mainParam;
        std::string delay = params.getString("delay");
#ifdef _WIN32
        if (action == "lock") {
            return engine::Result::success("", "lock not available in test");
        } else if (action == "sleep") {
            return engine::Result::success("", "sleep not available in test");
        } else if (action == "shutdown") {
            return engine::Result::success("", "shutdown blocked in test");
        } else if (action == "reboot") {
            return engine::Result::success("", "reboot blocked in test");
        } else if (action == "cancel") {
            return engine::Result::success("", "cancel");
        }
#else
        if (action == "lock") {
            return engine::Result::success("", "lock not available in test");
        } else if (action == "sleep") {
            return engine::Result::success("", "sleep not available in test");
        } else if (action == "shutdown") {
            return engine::Result::success("", "shutdown blocked in test");
        } else if (action == "reboot") {
            return engine::Result::success("", "reboot blocked in test");
        } else if (action == "cancel") {
            return engine::Result::success("", "cancel");
        }
#endif
        return engine::Result::error("", "sys_power: unknown action: " + action);
    }
};

static struct SysPowerReg { SysPowerReg() { engine::getDefaultRegister().registerCommand("sys_power", std::make_shared<SysPowerCommand>()); } } _sys_power_reg;

} }