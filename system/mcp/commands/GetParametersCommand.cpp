#include "GetParametersCommand.hpp"

#include <utility>

std::string_view GetParametersCommand::name() const {
    return "get_parameters";
}

std::optional<nlohmann::json> GetParametersCommand::handle(ApplicationContext& ctx, const nlohmann::json& /*msg*/) const {
    nlohmann::json params = nlohmann::json::array();
    for(const auto& parameter : ctx.moduleParameters) {
        params.push_back({
            {"name", parameter.name},
            {"type", parameter.type == ParameterType::Color ? "color" : "unknown"},
            {"default_value", parameter.defaultValue},
            {"value", parameter.value},
        });
    }
    return nlohmann::json{
        {"status", "ok"},
        {"command", "get_parameters"},
        {"count", ctx.moduleParameters.size()},
        {"parameters", std::move(params)},
    };
}
