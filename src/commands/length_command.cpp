#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/result.h"

#include <string>
#include <vector>

namespace lep {
namespace commands {

class LengthCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string subInput = params.mainParam;
        if (subInput.empty()) subInput = params.getString("text");
        if (subInput.empty()) return engine::Result::error("", "length: missing command block");

        std::vector<engine::Result> results = engine::execute(subInput);

        int total = 0;
        for (const auto& r : results) {
            if (!r.data.has_value()) continue;
            if (r.data.type() == typeid(std::string)) {
                total += static_cast<int>(std::any_cast<std::string>(r.data).size());
            } else if (r.data.type() == typeid(int)) {
                total += static_cast<int>(
                    std::to_string(std::any_cast<int>(r.data)).size());
            }
        }

        return engine::Result::success("", std::to_string(total));
    }

    std::string getMeta() const override {
        return R"(## 计算长度
length

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:子指令块（多行）
text:可选，子指令块

### 示例
- # 计算子指令结果 data 字段总长度
length#len1@sl1:
read#r1:./a.txt
sl1)";
    }
};

static struct LengthRegistrar {
    LengthRegistrar() { engine::getDefaultRegister().registerCommand("length", std::make_shared<LengthCommand>()); }
} _length_reg;

} // namespace commands
} // namespace lep