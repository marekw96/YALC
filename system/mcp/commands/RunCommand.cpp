#include "RunCommand.hpp"

#include "CommandHelpers.hpp"

#include <cstdint>

std::string_view RunCommand::name() const {
    return "run";
}

std::optional<nlohmann::json> RunCommand::handle(ApplicationContext& ctx, const nlohmann::json& msg) const {
    if(ctx.iterationsToGo > 0) {
        return makeErrorResponse("Run already in progress");
    }

    if(!ctx.animationLoaded) {
        return makeErrorResponse("No animation loaded; fix script errors and call reload_script");
    }

    if(!msg.contains("iterations") || !msg["iterations"].is_number_integer()) {
        return makeErrorResponse("Missing integer field: iterations");
    }

    const auto count = msg["iterations"].get<int64_t>();
    if(count <= 0) {
        return makeErrorResponse("iterations must be greater than 0");
    }

    ctx.recordedFrames = nlohmann::json::array();
    ctx.iterationsToGo = static_cast<uint32_t>(count);
    return std::nullopt;
}
