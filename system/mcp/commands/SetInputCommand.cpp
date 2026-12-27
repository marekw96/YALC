#include "SetInputCommand.hpp"

#include "CommandHelpers.hpp"

#include <algorithm>
#include <string>

std::string_view SetInputCommand::name() const {
    return "set_input";
}

std::optional<nlohmann::json> SetInputCommand::handle(ApplicationContext& ctx, const nlohmann::json& msg) const {
    if(ctx.iterationsToGo > 0) {
        return makeErrorResponse("Cannot set input while run is in progress");
    }

    if(!ctx.animationLoaded) {
        return makeErrorResponse("No animation loaded; fix script errors and call reload_script");
    }

    if(!msg.contains("name") || !msg["name"].is_string()) {
        return makeErrorResponse("Missing string field: name");
    }

    if(!msg.contains("value") || !msg["value"].is_boolean()) {
        return makeErrorResponse("Missing boolean field: value");
    }

    const auto inputName = msg["name"].get<std::string>();
    const bool value = msg["value"].get<bool>();

    const auto it = std::find_if(
        ctx.moduleInputs.begin(),
        ctx.moduleInputs.end(),
        [&inputName](const InputDescription& input) {
            return input.name == inputName;
        });
    if(it == ctx.moduleInputs.end()) {
        return makeErrorResponse("Unknown input: " + inputName);
    }

    if(it->type != InputType::DIGITAL) {
        return makeErrorResponse("Only digital inputs are supported");
    }

    ctx.vm.handleInput(inputName, value ? "1" : "0");

    return nlohmann::json{
        {"status", "ok"},
        {"command", "set_input"},
        {"name", inputName},
        {"value", value},
    };
}
