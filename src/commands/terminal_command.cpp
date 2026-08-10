#include "engine/global.h"
#include "engine/result.h"

namespace aip {
namespace commands {

class TerminalCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        // terminal 复用 execute 的实现（作为兜底）
        std::string cmd = params.mainParam;
        if (cmd.empty()) return engine::Result::error("", "terminal: missing command");
        auto execCmd = engine::getDefaultRegister().get("execute");
        if (execCmd) return execCmd->execute(params);
        return engine::Result::error("", "terminal: execute not registered");
    }
};

static struct TermReg { TermReg() { engine::getDefaultRegister().registerCommand("terminal", std::make_shared<TerminalCommand>()); } } _term_reg;

} }