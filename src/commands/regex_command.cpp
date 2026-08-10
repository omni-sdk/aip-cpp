#include "engine/global.h"
#include "engine/workspace.h"
#include "engine/result.h"
#include <string>
#include <regex>
#include <sstream>

namespace aip {
namespace commands {

class RegexCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string pattern = params.mainParam;
        if (pattern.empty()) return engine::Result::error("", "regex: missing pattern");
        std::string subInput = params.getString("text");
        if (subInput.empty()) return engine::Result::error("", "regex: missing text parameter");

        std::regex re;
        try { re = std::regex(pattern); }
        catch (const std::exception& e) { return engine::Result::error("", "regex: invalid pattern"); }

        auto results = engine::execute(subInput);
        std::string textContent;
        for (const auto& r : results) {
            if (r.data.has_value() && r.data.type() == typeid(std::string))
                textContent += std::any_cast<std::string>(r.data);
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
};

static struct RegexReg { RegexReg() { engine::getDefaultRegister().registerCommand("regex", std::make_shared<RegexCommand>()); } } _regex_reg;
} }