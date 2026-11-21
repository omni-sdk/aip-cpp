#include "engine/global.h"

#include "engine/extract.h"

namespace lep {
namespace engine {

Register& getDefaultRegister() {
    static Register instance;
    return instance;
}

Executor& getDefaultExecutor() {
    static Executor instance(&getDefaultRegister());
    return instance;
}

std::vector<Result> execute(const std::string& input) { return getDefaultExecutor().execute(input); }
std::vector<Result> inspect(const std::string& input) { return getDefaultExecutor().inspect(input); }
Result executeSingle(const std::string& input) { return getDefaultExecutor().executeSingle(input); }
void registerCommand(const std::string& name, std::shared_ptr<Command> cmd) { getDefaultRegister().registerCommand(name, cmd); }
void unregisterCommand(const std::string& name) { getDefaultRegister().unregisterCommand(name); }
int removeAllCommands() { return getDefaultRegister().removeAll(); }
std::vector<std::string> listCommands() { return getDefaultRegister().list(); }
bool hasCommand(const std::string& name) { return getDefaultRegister().has(name); }
void setAllowedCommands(const std::vector<std::string>& cmds) { getDefaultRegister().setAllowedCommands(cmds); }

std::pair<std::vector<std::string>, std::string> extractCommands(const std::string& input) {
    return ExtractCommands(input);
}

} // namespace engine
} // namespace lep