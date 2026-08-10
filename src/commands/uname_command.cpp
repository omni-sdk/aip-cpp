#include "engine/global.h"
#include "engine/result.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/utsname.h>
#endif

namespace aip {
namespace commands {

class UnameCommand : public engine::Command {
public:
    engine::Result execute(const engine::Params&) override {
#ifdef _WIN32
        return engine::Result::success("", std::string("Windows"));
#else
        struct utsname buf;
        if (uname(&buf) == 0) return engine::Result::success("", std::string(buf.sysname));
        return engine::Result::error("", "uname: failed");
#endif
    }
};

static struct UnameReg { UnameReg() { engine::getDefaultRegister().registerCommand("uname", std::make_shared<UnameCommand>()); } } _uname_reg;
} }