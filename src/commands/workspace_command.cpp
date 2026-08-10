#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"

namespace aip {
namespace commands {

class WorkspaceCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string path = params.mainParam;
        if (!path.empty()) engine::setWorkspaceRoot(path);
        return engine::Result::success("", engine::getWorkspaceRoot());
    }
};

static struct WsReg { WsReg() { engine::getDefaultRegister().registerCommand("workspace", std::make_shared<WorkspaceCommand>()); } } _ws_reg;
} }