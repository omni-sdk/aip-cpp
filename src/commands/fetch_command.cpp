#include "engine/global.h"
#include "engine/result.h"
#include <string>
#include <sstream>
#include <atomic>
#include <cstdlib>

namespace aip {
namespace commands {

class FetchCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params& params) override {
        std::string url = params.mainParam;
        if (url.empty()) return engine::Result::error("", "fetch: missing url");

        std::string method = params.getString("method");
        std::string payload = params.getString("payload");
        std::string save = params.getString("save");
        std::string proxy = params.getString("proxy");
        std::string timeout = params.getString("timeout");

        std::ostringstream cmd;
        cmd << "curl -sS -L --max-time 10 --connect-timeout 5";
        if (!proxy.empty()) cmd << " --proxy " << proxy;
        if (!method.empty()) cmd << " -X " << method;
        if (!payload.empty()) cmd << " -d '" << payload << "'";
        if (!save.empty()) cmd << " -o '" << save << "'";
        cmd << " '" << url << "' 2>&1";

        static std::atomic<int> ctr{1};
        int n = ctr++;
        std::string id = "_f" + std::to_string(n);
        if (id.size() < 2) id += "xx";
        return engine::executeSingle("execute#" + id + ":" + cmd.str());
    }
};

static struct FetchReg { FetchReg() { engine::getDefaultRegister().registerCommand("fetch", std::make_shared<FetchCommand>()); } } _fetch_reg;

} }