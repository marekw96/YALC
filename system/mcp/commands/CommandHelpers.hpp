#pragma once

#include "../ApplicationContext.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

inline nlohmann::json makeErrorResponse(std::string_view message) {
    return {
        {"status", "error"},
        {"message", message},
    };
}

inline std::optional<nlohmann::json> validateStepCommand(
    const ApplicationContext& ctx,
    const nlohmann::json& msg,
    uint32_t& outIterations
) {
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

    outIterations = static_cast<uint32_t>(count);
    return std::nullopt;
}

inline bool loadAnimationFile(const std::string& path, std::string& outCode, std::string& outError) {
    if(!std::filesystem::is_regular_file(path)) {
        outError = "Animation file does not exist: " + path;
        return false;
    }

    std::ifstream file(path);
    if(!file.is_open()) {
        outError = "Failed to open animation file: " + path;
        return false;
    }

    outCode.assign((std::istreambuf_iterator<char>(file)),
                   std::istreambuf_iterator<char>());
    if(outCode.find_first_not_of(" \t\r\n") == std::string::npos) {
        outError = "Animation file is empty: " + path;
        return false;
    }

    return true;
}
