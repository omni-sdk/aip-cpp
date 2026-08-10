#include "engine/global.h"
#include "engine/result.h"
#include "configure/configure.h"
#include <sstream>

namespace aip {
namespace commands {

class ConfigCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string key = params.getString("key");
        std::string value = params.getString("value");
        if (key.empty()) {
            auto all = aip::configure::exportAll();
            std::ostringstream oss;
            for (const auto& [k, v] : all) {
                if (v.type() == typeid(std::string))
                    oss << k << ":" << std::any_cast<std::string>(v) << "\n";
            }
            return engine::Result::success("", oss.str());
        }
        if (!value.empty()) aip::configure::set(key, std::string(value));
        return engine::Result::success("", aip::configure::getString(key));
    }
};

static struct ConfigReg { ConfigReg() { engine::getDefaultRegister().registerCommand("config", std::make_shared<ConfigCommand>()); } } _config_reg;
} }