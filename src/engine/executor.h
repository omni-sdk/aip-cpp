#pragma once

#include <vector>
#include <string>
#include "register.h"
#include "result.h"

namespace lep {
namespace engine {

class Executor {
public:
    explicit Executor(Register* reg) : reg_(reg) {}

    std::vector<Result> execute(const std::string& input);
    std::vector<Result> inspect(const std::string& input);
    Result executeSingle(const std::string& input);

private:
    Register* reg_;

    Result executeOneCommand(const std::string& cmdName, const std::string& id, const Params& params);
    Result executeQuery(const std::string& cmdName, const std::string& id);
    void appendSkippedResults(std::vector<Result>& results, const std::vector<std::string>& lines, int startIdx);
};

} // namespace engine
} // namespace lep