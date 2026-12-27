#include "SkipCommand.hpp"

#include "CommandHelpers.hpp"

#include <cstdint>

std::string_view SkipCommand::name() const {
    return "skip";
}

std::optional<nlohmann::json> SkipCommand::handle(ApplicationContext& ctx, const nlohmann::json& msg) const {
    uint32_t count = 0;
    if(auto err = validateStepCommand(ctx, msg, count)) {
        return err;
    }

    ctx.runMode = RunMode::Skip;
    ctx.recordedFrames = nlohmann::json::array();
    ctx.iterationsToGo = count;
    return std::nullopt;
}
