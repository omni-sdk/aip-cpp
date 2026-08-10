#pragma once

#include <memory>
#include <string>
#include <vector>
#include "register.h"
#include "executor.h"
#include "result.h"

namespace aip {
namespace engine {

Register& getDefaultRegister();
Executor& getDefaultExecutor();

std::vector<Result> execute(const std::string& input);
std::vector<Result> inspect(const std::string& input);
Result executeSingle(const std::string& input);

void registerCommand(const std::string& name, std::shared_ptr<Command> cmd);
void unregisterCommand(const std::string& name);
int removeAllCommands();
std::vector<std::string> listCommands();
bool hasCommand(const std::string& name);
void setAllowedCommands(const std::vector<std::string>& cmds);

} // namespace engine
} // namespace aip