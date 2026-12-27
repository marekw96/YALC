#pragma once

#include "ICommand.hpp"

class SetParameterCommand final : public ICommand {
public:
    std::string_view name() const override;
    std::optional<nlohmann::json> handle(ApplicationContext& ctx, const nlohmann::json& msg) const override;
};
