#pragma once

#include <nlohmann/json.hpp>
#include <string_view>

inline nlohmann::json makeErrorResponse(std::string_view message) {
    return {
        {"status", "error"},
        {"message", message},
    };
}
