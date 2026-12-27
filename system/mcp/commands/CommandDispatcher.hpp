#pragma once

#include "../ApplicationContext.hpp"
#include "ICommand.hpp"

#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

class CommandDispatcher {
public:
    void registerCommand(std::unique_ptr<ICommand> command);
    std::optional<nlohmann::json> dispatch(ApplicationContext& ctx, std::string_view raw) const;

private:
    std::unordered_map<std::string, std::unique_ptr<ICommand>> commands;
};
