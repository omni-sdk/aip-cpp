#include "engine/global.h"
#include "engine/metaprovider.h"
#include "engine/result.h"
#include "configure/configure.h"

#include <cctype>
#include <string>
#include <vector>

namespace lep {
namespace commands {

namespace {

std::string trimSpace(const std::string& s) {
    size_t f = s.find_first_not_of(" \t\r\n");
    if (f == std::string::npos) return "";
    size_t l = s.find_last_not_of(" \t\r\n");
    return s.substr(f, l - f + 1);
}

// 以临时 multi/continue 模式执行子指令块
std::vector<engine::Result> executeBlock(const std::string& input) {
    std::string prevMode = configure::getString("mode");
    std::string prevOnError = configure::getString("on_error");
    configure::set("mode", std::string("multi"));
    configure::set("on_error", std::string("continue"));

    engine::Executor executor(&engine::getDefaultRegister());
    std::vector<engine::Result> results = executor.execute(input);

    configure::set("mode", prevMode);
    configure::set("on_error", prevOnError);
    return results;
}

std::string fieldValue(const engine::Result& r, const std::string& field) {
    if (field == "code") return r.code;
    if (field == "text") return r.text;
    if (field == "data") {
        if (!r.data.has_value()) return "";
        if (r.data.type() == typeid(std::string)) return std::any_cast<std::string>(r.data);
        if (r.data.type() == typeid(int)) return std::to_string(std::any_cast<int>(r.data));
        return "";
    }
    return "";
}

bool isAllDigits(const std::string& s) {
    if (s.empty()) return false;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') i = 1;
    if (i >= s.size()) return false;
    for (; i < s.size(); ++i) {
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    return true;
}

bool matchValue(const std::string& actual, const std::string& expected,
                const std::string& op) {
    if (op == ">" || op == "<" || op == ">=" || op == "<=") {
        if (!isAllDigits(actual) || !isAllDigits(expected)) return false;
        long long a = std::stoll(actual);
        long long b = std::stoll(expected);
        if (op == ">") return a > b;
        if (op == "<") return a < b;
        if (op == ">=") return a >= b;
        return a <= b;
    }
    if (op == "==") {
        if (expected == "*") return !actual.empty();
        return actual == expected;
    }
    if (op == "!=") {
        if (expected == "*") return actual.empty();
        return actual != expected;
    }
    return false;
}

// 基础条件：[id.field]op值
bool evaluateBasic(const std::string& expr, const std::vector<engine::Result>& results,
                   bool& ok) {
    ok = false;
    std::string e = trimSpace(expr);
    if (e.empty() || e.front() != '[') return false;

    size_t rb = e.find(']');
    if (rb == std::string::npos) return false;

    std::string ref = e.substr(1, rb - 1);
    std::string rest = trimSpace(e.substr(rb + 1));

    std::string op;
    std::string expected;
    static const char* kOps[] = {">=", "<=", "==", "!=", ">", "<"};
    for (const char* candidate : kOps) {
        std::string c(candidate);
        if (rest.compare(0, c.size(), c) == 0) {
            op = c;
            expected = trimSpace(rest.substr(c.size()));
            break;
        }
    }
    if (op.empty()) return false;

    size_t dot = ref.rfind('.');
    if (dot == std::string::npos) return false;

    std::string id = ref.substr(0, dot);
    std::string field = ref.substr(dot + 1);

    const engine::Result* matched = nullptr;
    for (const auto& r : results) {
        if (r.id == id) { matched = &r; break; }
    }
    ok = true;
    if (!matched) return false;

    return matchValue(fieldValue(*matched, field), expected, op);
}

// 条件表达式求值：支持 ||、&&、!
bool evaluateCondition(const std::string& expr, const std::vector<engine::Result>& results,
                       bool& ok) {
    std::string e = trimSpace(expr);
    if (e.empty()) { ok = false; return false; }

    size_t orPos = e.find("||");
    if (orPos != std::string::npos) {
        std::string left = e.substr(0, orPos);
        std::string right = e.substr(orPos + 2);
        bool lok = false, rok = false;
        bool lv = evaluateCondition(left, results, lok);
        if (!lok) { ok = false; return false; }
        if (lv) { ok = true; return true; }
        bool rv = evaluateCondition(right, results, rok);
        ok = rok;
        return rv;
    }

    size_t andPos = e.find("&&");
    if (andPos != std::string::npos) {
        std::string left = e.substr(0, andPos);
        std::string right = e.substr(andPos + 2);
        bool lok = false, rok = false;
        bool lv = evaluateCondition(left, results, lok);
        if (!lok) { ok = false; return false; }
        if (!lv) { ok = true; return false; }
        bool rv = evaluateCondition(right, results, rok);
        ok = rok;
        return rv;
    }

    if (e.front() == '!') {
        bool subOk = false;
        bool v = evaluateCondition(e.substr(1), results, subOk);
        ok = subOk;
        return subOk ? !v : false;
    }

    return evaluateBasic(e, results, ok);
}

// 合并多条执行结果为单一 Result（与 Go 版 mergeResults 对齐）
engine::Result mergeResults(const std::vector<engine::Result>& results) {
    std::vector<engine::Result> valid;
    for (const auto& r : results) {
        if (r.id == "parse_error") continue;
        valid.push_back(r);
    }
    if (valid.empty()) return engine::Result::success("", std::string(""));
    if (valid.size() == 1) return valid[0];
    for (const auto& r : valid) {
        if (r.code != "20") return r;
    }
    for (auto it = valid.rbegin(); it != valid.rend(); ++it) {
        if (it->id.empty() && it->data.has_value()) return *it;
    }
    return valid.back();
}

} // namespace

class WhenCommand : public engine::Command, public engine::MetaProvider {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string execInput = params.mainParam;
        if (execInput.empty()) execInput = params.getString("exec");
        if (execInput.empty()) return engine::Result::error("", "when: missing exec parameter");

        std::string ifExpr = trimSpace(params.getString("if"));
        if (ifExpr.empty()) return engine::Result::error("", "when: missing if parameter");

        std::string thenInput = params.getString("then");
        if (thenInput.empty()) return engine::Result::error("", "when: missing then parameter");

        std::string elseInput = params.getString("else");

        std::vector<engine::Result> execResults = executeBlock(execInput);

        bool ok = false;
        bool conditionMet = evaluateCondition(ifExpr, execResults, ok);
        if (!ok) {
            return engine::Result::error("", "when: invalid if expression: " + ifExpr);
        }

        if (conditionMet) return mergeResults(executeBlock(thenInput));
        if (!elseInput.empty()) return mergeResults(executeBlock(elseInput));

        return engine::Result::success("", "condition not met");
    }

    std::string getMeta() const override {
        return R"(## 条件触发执行
when

### 参数说明
id:参考id规则
sentry:参考sentry规则
主参数:待执行的子指令块（多行）
if:条件表达式，如 [id.code]==20，支持 && || ! 与 > < >= <= == !=
then:条件成立时执行的指令块
else:可选，条件不成立时执行的指令块

### 示例
- # 前置指令成功则执行 then
when#w1@sw1:
uname#c1:
sw1
if:[c1.code]==20
then:uname#c2:
else:uname#c3:)";
    }
};

static struct WhenRegistrar {
    WhenRegistrar() { engine::getDefaultRegister().registerCommand("when", std::make_shared<WhenCommand>()); }
} _when_reg;

} // namespace commands
} // namespace lep