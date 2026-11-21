#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/result.h"

namespace lep {
namespace commands {

// say 指令：对"人"的输出通道，内容透传给前端，无实质执行结果。
// 单工模式（Simplex），结果不进入结果集，调用方无感知。
class SayCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params&) override {
        engine::Result r = engine::Result::success("", std::string(""));
        r.simplex = true;
        return r;
    }

    std::string getMeta() const override {
        return R"(## 消息展示（用于和用户对话）
say

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:需要向用户展示的内容，允许为空

### 示例
- # 单行展示
say#s1:我先看下目录

- # 多行展示
say#s1@s2:
多行内容第一行
多行内容第二行
s2)";
    }
};

static struct SayRegistrar {
    SayRegistrar() { engine::getDefaultRegister().registerCommand("say", std::make_shared<SayCommand>()); }
} _say_reg;

} // namespace commands
} // namespace lep