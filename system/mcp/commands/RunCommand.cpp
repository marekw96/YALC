#include "RunCommand.hpp"

#include "CommandHelpers.hpp"

#include <cstdint>

std::string_view RunCommand::name() const {
    return "run";
}

std::optional<nlohmann::json> RunCommand::handle(ApplicationContext& ctx, const nlohmann::json& msg) const {
    uint32_t count = 0;
    if(auto err = validateStepCommand(ctx, msg, count)) {
        return err;
    }

    ctx.runMode = RunMode::Run;
    ctx.recordedFrames = nlohmann::json::array();
    ctx.iterationsToGo = count;
    return std::nullopt;
}
