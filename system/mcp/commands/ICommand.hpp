#pragma once

#include "../ApplicationContext.hpp"

#include <nlohmann/json.hpp>
#include <optional>
#include <string_view>

class ICommand {
public:
    virtual ~ICommand() = default;
    virtual std::string_view name() const = 0;
    // Returns std::nullopt when the main loop sends the response asynchronously.
    virtual std::optional<nlohmann::json> handle(ApplicationContext& ctx, const nlohmann::json& msg) const = 0;
};
