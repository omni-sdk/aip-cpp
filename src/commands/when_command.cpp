#include "engine/global.h"
#include "engine/result.h"
#include <string>
#include <sstream>
#include <regex>
#include <vector>

namespace aip {
namespace commands {

class WhenCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string subCmd = params.mainParam;
        std::string cond = params.getString("if");
        std::string thenCmd = params.getString("then");
        std::string elseCmd = params.getString("else");

        if (subCmd.empty() || cond.empty() || thenCmd.empty())
            return engine::Result::error("", "when: missing required parameters");

        auto results = engine::execute(subCmd);
        bool conditionMet = evaluateCondition(results, cond);

        if (conditionMet) {
            auto thenResults = engine::execute(thenCmd);
            if (!thenResults.empty()) return thenResults[0];
        } else if (!elseCmd.empty()) {
            auto elseResults = engine::execute(elseCmd);
            if (!elseResults.empty()) return elseResults[0];
        }
        return engine::Result::success("", "when: done");
    }

private:
    bool evaluateCondition(const std::vector<engine::Result>& results, const std::string& cond) {
        // 替换引用：[id.code] -> results[?].code, [id.text] -> results[?].text, [id.data] -> data
        std::string expr = cond;
        std::regex refRegex("\\[(\\S+?)\\.(\\S+?)\\]");
        std::smatch match;
        std::string resultExpr = expr;
        while (std::regex_search(resultExpr, match, refRegex)) {
            std::string refId = match[1];
            std::string refField = match[2];
            // 查找对应结果
            std::string value;
            for (auto& res : results) {
                if (res.id == refId) {
                    if (refField == "code") value = res.code;
                    else if (refField == "text") value = res.text;
                    else if (refField == "data" && res.data.has_value() && res.data.type() == typeid(std::string))
                        value = std::any_cast<std::string>(res.data);
                    break;
                }
            }
            if (value.empty()) value = "0";
            resultExpr = match.prefix().str() + value + match.suffix().str();
        }
        // 简单的布尔表达式求值（支持 ==, !=, &&, ||）
        // 此处直接解析为 true/false，支持 code==20 这种比较
        // 简易求值器
        return evalSimpleExpr(resultExpr);
    }

    bool evalSimpleExpr(const std::string& expr) {
        // 去除空格
        std::string s = expr;
        s.erase(std::remove_if(s.begin(), s.end(), ::isspace), s.end());
        // 处理 || 和 &&
        std::vector<std::string> orParts = split(s, "||");
        for (auto& orp : orParts) {
            std::vector<std::string> andParts = split(orp, "&&");
            bool andResult = true;
            for (auto& andp : andParts) {
                andResult = andResult && evalSingleCond(andp);
            }
            if (andResult) return true;
        }
        return false;
    }

    bool evalSingleCond(const std::string& cond) {
        // 支持 ==, !=, >, >=, <, <=
        std::string op;
        if (cond.find("==") != std::string::npos) op = "==";
        else if (cond.find("!=") != std::string::npos) op = "!=";
        else if (cond.find(">=") != std::string::npos) op = ">=";
        else if (cond.find("<=") != std::string::npos) op = "<=";
        else if (cond.find(">") != std::string::npos) op = ">";
        else if (cond.find("<") != std::string::npos) op = "<";
        else {
            // 直接作为布尔值
            return cond == "true" || cond == "20" || cond == "0";
        }
        auto pos = cond.find(op);
        std::string left = cond.substr(0, pos);
        std::string right = cond.substr(pos + op.size());
        // 转换数字
        int lv = std::stoi(left);
        int rv = std::stoi(right);
        if (op == "==") return lv == rv;
        if (op == "!=") return lv != rv;
        if (op == ">") return lv > rv;
        if (op == "<") return lv < rv;
        if (op == ">=") return lv >= rv;
        if (op == "<=") return lv <= rv;
        return false;
    }

    std::vector<std::string> split(const std::string& s, const std::string& delim) {
        std::vector<std::string> res;
        size_t start = 0, end;
        while ((end = s.find(delim, start)) != std::string::npos) {
            res.push_back(s.substr(start, end - start));
            start = end + delim.length();
        }
        if (start < s.length()) res.push_back(s.substr(start));
        return res;
    }
};

static struct WhenReg { WhenReg() { engine::getDefaultRegister().registerCommand("when", std::make_shared<WhenCommand>()); } } _when_reg;

} }