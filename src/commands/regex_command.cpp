#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/encoding.h"
#include "engine/result.h"

#include <regex>
#include <sstream>
#include <string>

namespace aip {
namespace commands {

class RegexCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        // 获取正则表达式：主参数含换行则用主参数，否则用 reg 参数，再否则用主参数
        std::string pattern;
        if (params.mainParam.find('\n') != std::string::npos) {
            // trim
            size_t f = params.mainParam.find_first_not_of(" \t\r\n");
            size_t l = params.mainParam.find_last_not_of(" \t\r\n");
            pattern = (f == std::string::npos) ? "" : params.mainParam.substr(f, l - f + 1);
        } else {
            pattern = params.getString("reg");
            if (pattern.empty()) pattern = params.mainParam;
        }
        if (pattern.empty()) return engine::Result::error("", "regex: missing regex pattern");

        std::regex re;
        try {
            re = std::regex(pattern);
        } catch (const std::exception& e) {
            return engine::Result::error("", std::string("regex: invalid pattern: ") + e.what());
        }

        std::string subInput = params.getString("text");
        if (subInput.empty()) {
            return engine::Result::error("", "regex: missing text parameter with commands");
        }

        std::string encodingStr = engine::normalizeEncoding(params.getString("encoding"));
        if (encodingStr.empty()) encodingStr = "utf-8";

        auto results = engine::execute(subInput);
        std::string textContent;
        for (const auto& r : results) {
            if (r.code == "20" && r.data.has_value() && r.data.type() == typeid(std::string)) {
                textContent += std::any_cast<std::string>(r.data);
            }
        }

        // 若目标编码非 UTF-8，则将文本按指定编码解码（实际上 engine 已返回 UTF-8，此处仅作兼容）
        if (encodingStr != "utf-8" && encodingStr != "utf8") {
            std::string decoded;
            std::string errMsg;
            if (!engine::decodeToUtf8(textContent, encodingStr, decoded, errMsg)) {
                return engine::Result::error("", "regex: decode failed: " + errMsg);
            }
            textContent = decoded;
        }

        std::ostringstream oss;
        auto begin = std::sregex_iterator(textContent.begin(), textContent.end(), re);
        auto end = std::sregex_iterator();
        bool first = true;
        for (auto it = begin; it != end; ++it) {
            std::string match = it->str();
            if (it->size() > 1) match = (*it)[1].str();
            if (!first) oss << "\n";
            oss << match;
            first = false;
        }
        return engine::Result::success("", oss.str());
    }

    std::string getMeta() const override {
        return R"(## 正则匹配
regex

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:正则表达式（多行模式）或留空
reg:可选，正则表达式
text:子指令内容，多行sentry模式
encoding:可选，编码[utf8|gbk|gb2312|gb18030|big5]，默认utf8

### 示例
- # 从子指令结果中提取数字
regex#rg1:(\d+)
text@rblock:
read#r1:./a.txt
rblock)";
    }
};

static struct RegexRegistrar {
    RegexRegistrar() { engine::getDefaultRegister().registerCommand("regex", std::make_shared<RegexCommand>()); }
} _regex_reg;

} // namespace commands
} // namespace aip