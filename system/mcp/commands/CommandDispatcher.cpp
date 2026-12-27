#include "CommandDispatcher.hpp"

#include "CommandHelpers.hpp"

#include <print>

void CommandDispatcher::registerCommand(std::unique_ptr<ICommand> command) {
    if(!command) {
        return;
    }
    // Own the key string so lookup does not depend on command lifetime order.
    std::string key(command->name());
    commands.insert_or_assign(std::move(key), std::move(command));
}

std::optional<nlohmann::json> CommandDispatcher::dispatch(ApplicationContext& ctx, std::string_view raw) const {
    try {
        const auto msg = nlohmann::json::parse(raw);
        std::println("Received JSON: {}", msg.dump());

        if(!msg.contains("command") || !msg["command"].is_string()) {
            return makeErrorResponse("Missing string field: command");
        }

        const auto commandName = msg["command"].get<std::string>();
        const auto it = commands.find(commandName);
        if(it == commands.end()) {
            return makeErrorResponse("Unknown command: " + commandName);
        }

        return it->second->handle(ctx, msg);
    } catch(const nlohmann::json::exception& e) {
        return makeErrorResponse(e.what());
    }
}
