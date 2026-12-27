#include "SetParameterCommand.hpp"

#include "CommandHelpers.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace {

bool isValidHexColor(std::string_view value) {
    return value.size() == 6 &&
           std::all_of(value.begin(), value.end(), [](unsigned char ch) {
               return std::isxdigit(ch) != 0;
           });
}

}  // namespace

std::string_view SetParameterCommand::name() const {
    return "set_parameter";
}

std::optional<nlohmann::json> SetParameterCommand::handle(ApplicationContext& ctx, const nlohmann::json& msg) const {
    if(ctx.iterationsToGo > 0) {
        return makeErrorResponse("Cannot set parameter while run is in progress");
    }

    if(!ctx.animationLoaded) {
        return makeErrorResponse("No animation loaded; fix script errors and call reload_script");
    }

    if(!msg.contains("name") || !msg["name"].is_string()) {
        return makeErrorResponse("Missing string field: name");
    }

    if(!msg.contains("value") || !msg["value"].is_string()) {
        return makeErrorResponse("Missing string field: value");
    }

    const auto paramName = msg["name"].get<std::string>();
    const auto value = msg["value"].get<std::string>();

    const auto it = std::find_if(
        ctx.moduleParameters.begin(),
        ctx.moduleParameters.end(),
        [&paramName](const ParameterDescription& param) {
            return param.name == paramName;
        });
    if(it == ctx.moduleParameters.end()) {
        return makeErrorResponse("Unknown parameter: " + paramName);
    }

    if(it->type != ParameterType::Color) {
        return makeErrorResponse("Unsupported parameter type for: " + paramName);
    }

    if(!isValidHexColor(value)) {
        return makeErrorResponse("value must be 6 hex characters (RRGGBB)");
    }

    ctx.vm.setColorParameterValue(paramName, value);
    it->value = value;

    return nlohmann::json{
        {"status", "ok"},
        {"command", "set_parameter"},
        {"name", paramName},
        {"value", value},
    };
}
