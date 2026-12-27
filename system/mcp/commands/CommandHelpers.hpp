#pragma once

#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

inline nlohmann::json makeErrorResponse(std::string_view message) {
    return {
        {"status", "error"},
        {"message", message},
    };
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
