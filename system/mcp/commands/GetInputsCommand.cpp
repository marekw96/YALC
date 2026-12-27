#include "GetInputsCommand.hpp"

#include <utility>

namespace {

const char* inputTypeToString(InputType type) {
    switch(type) {
        case InputType::DIGITAL: return "digital";
        case InputType::ANALOG: return "analog";
        case InputType::RAW: return "raw";
        case InputType::INVALID:
        default: return "invalid";
    }
}

}  // namespace

std::string_view GetInputsCommand::name() const {
    return "get_inputs";
}

std::optional<nlohmann::json> GetInputsCommand::handle(ApplicationContext& ctx, const nlohmann::json& /*msg*/) const {
    nlohmann::json inputs = nlohmann::json::array();
    for(const auto& input : ctx.moduleInputs) {
        inputs.push_back({
            {"name", input.name},
            {"type", inputTypeToString(input.type)},
        });
    }
    return nlohmann::json{
        {"status", "ok"},
        {"command", "get_inputs"},
        {"count", ctx.moduleInputs.size()},
        {"inputs", std::move(inputs)},
    };
}
