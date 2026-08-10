#include "engine/global.h"
#include "engine/result.h"
#include <string>
#include <vector>

namespace aip {
namespace commands {

class LengthCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        // length 的 text 参数包含子指令（支持多行哨兵块或单行参数）
        std::string subInput = params.getString("text");
        if (subInput.empty()) {
            // 兼容主参数单行模式：如果 text 为空，则使用主参数作为子指令
            subInput = params.mainParam;
        }
        if (subInput.empty()) return engine::Result::error("", "length: missing command");
        auto results = engine::execute(subInput);
        int total = 0;
        for (const auto& r : results) {
            if (r.code == "20" && r.data.has_value() && r.data.type() == typeid(std::string))
                total += static_cast<int>(std::any_cast<std::string>(r.data).size());
        }
        return engine::Result::success("", total);
    }
};

static struct LengthReg { LengthReg() { engine::getDefaultRegister().registerCommand("length", std::make_shared<LengthCommand>()); } } _length_reg;

} }