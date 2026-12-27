#include "QuitCommand.hpp"

std::string_view QuitCommand::name() const {
    return "quit";
}

std::optional<nlohmann::json> QuitCommand::handle(ApplicationContext& ctx, const nlohmann::json& /*msg*/) const {
    ctx.iterationsToGo = 0;
    ctx.recordedFrames = nlohmann::json::array();
    ctx.shouldEnd = true;

    return nlohmann::json{
        {"status", "ok"},
        {"command", "quit"},
    };
}
