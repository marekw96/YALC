#include <iostream>

#include <fstream>
#include <string>

#include <cstdint>
#include <cstdio>
#include "Time.hpp"
#include "../../pythonAnimations/AnimationEngine.hpp"
#include "MemoryDisplay.hpp"
#include "UnixSocketServer.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <format>
#include <nlohmann/json.hpp>
#include <print>
#include <string_view>
#include <ranges>
#include <utility>

struct OutputCapture {
    std::string stdoutBuf;
    std::string stderrBuf;
};

void onVmStdout(void* ctx, const char* str, size_t len) {
    auto* capture = static_cast<OutputCapture*>(ctx);
    capture->stdoutBuf.append(str, len);
    std::fwrite(str, 1, len, stdout);
}

void onVmError(void* ctx, const char* str, size_t len) {
    auto* capture = static_cast<OutputCapture*>(ctx);
    capture->stderrBuf.append(str, len);
    std::fwrite(str, 1, len, stderr);
}

bool isValidHexColor(std::string_view value) {
    return value.size() == 6 &&
           std::all_of(value.begin(), value.end(), [](unsigned char ch) {
               return std::isxdigit(ch) != 0;
           });
}

const char* inputTypeToString(InputType type) {
    switch(type) {
        case InputType::DIGITAL: return "digital";
        case InputType::ANALOG: return "analog";
        case InputType::RAW: return "raw";
        case InputType::INVALID:
        default: return "invalid";
    }
}

void sendError(UnixSocketServer& server, std::string_view message) {
    const nlohmann::json reply = {
        {"status", "error"},
        {"message", message},
    };
    server.sendMessage(reply.dump());
}

void handlePacket(
    UnixSocketServer& server,
    const std::string& raw,
    AnimationEngine<MemoryDisplay>& vm,
    std::vector<ParameterDescription>& moduleParameters,
    const std::vector<InputDescription>& moduleInputs,
    uint32_t& iterationsToGo,
    nlohmann::json& recordedFrames) {
    try {
        const auto msg = nlohmann::json::parse(raw);
        std::println("Received JSON: {}", msg.dump());

        if(!msg.contains("command") || !msg["command"].is_string()) {
            sendError(server, "Missing string field: command");
            return;
        }

        const auto command = msg["command"].get<std::string>();
        if(command == "run") {
            if(iterationsToGo > 0) {
                sendError(server, "Run already in progress");
                return;
            }

            if(!msg.contains("iterations") || !msg["iterations"].is_number_integer()) {
                sendError(server, "Missing integer field: iterations");
                return;
            }

            const auto count = msg["iterations"].get<int64_t>();
            if(count <= 0) {
                sendError(server, "iterations must be greater than 0");
                return;
            }

            recordedFrames = nlohmann::json::array();
            iterationsToGo = static_cast<uint32_t>(count);
            return;
        }

        if(command == "get_parameters") {
            nlohmann::json params = nlohmann::json::array();
            for(const auto& parameter : moduleParameters) {
                params.push_back({
                    {"name", parameter.name},
                    {"type", parameter.type == ParameterType::Color ? "color" : "unknown"},
                    {"default_value", parameter.defaultValue},
                    {"value", parameter.value},
                });
            }
            const nlohmann::json reply = {
                {"status", "ok"},
                {"command", "get_parameters"},
                {"count", moduleParameters.size()},
                {"parameters", std::move(params)},
            };
            server.sendMessage(reply.dump());
            return;
        }

        if(command == "set_parameter") {
            if(iterationsToGo > 0) {
                sendError(server, "Cannot set parameter while run is in progress");
                return;
            }

            if(!msg.contains("name") || !msg["name"].is_string()) {
                sendError(server, "Missing string field: name");
                return;
            }

            if(!msg.contains("value") || !msg["value"].is_string()) {
                sendError(server, "Missing string field: value");
                return;
            }

            const auto name = msg["name"].get<std::string>();
            const auto value = msg["value"].get<std::string>();

            const auto it = std::find_if(
                moduleParameters.begin(),
                moduleParameters.end(),
                [&name](const ParameterDescription& param) {
                    return param.name == name;
                });
            if(it == moduleParameters.end()) {
                sendError(server, "Unknown parameter: " + name);
                return;
            }

            if(it->type != ParameterType::Color) {
                sendError(server, "Unsupported parameter type for: " + name);
                return;
            }

            if(!isValidHexColor(value)) {
                sendError(server, "value must be 6 hex characters (RRGGBB)");
                return;
            }

            vm.setColorParameterValue(name, value);
            it->value = value;

            const nlohmann::json reply = {
                {"status", "ok"},
                {"command", "set_parameter"},
                {"name", name},
                {"value", value},
            };
            server.sendMessage(reply.dump());
            return;
        }

        if(command == "get_inputs") {
            nlohmann::json inputs = nlohmann::json::array();
            for(const auto& input : moduleInputs) {
                inputs.push_back({
                    {"name", input.name},
                    {"type", inputTypeToString(input.type)},
                });
            }
            const nlohmann::json reply = {
                {"status", "ok"},
                {"command", "get_inputs"},
                {"count", moduleInputs.size()},
                {"inputs", std::move(inputs)},
            };
            server.sendMessage(reply.dump());
            return;
        }

        if(command == "set_input") {
            if(iterationsToGo > 0) {
                sendError(server, "Cannot set input while run is in progress");
                return;
            }

            if(!msg.contains("name") || !msg["name"].is_string()) {
                sendError(server, "Missing string field: name");
                return;
            }

            if(!msg.contains("value") || !msg["value"].is_boolean()) {
                sendError(server, "Missing boolean field: value");
                return;
            }

            const auto name = msg["name"].get<std::string>();
            const bool value = msg["value"].get<bool>();

            const auto it = std::find_if(
                moduleInputs.begin(),
                moduleInputs.end(),
                [&name](const InputDescription& input) {
                    return input.name == name;
                });
            if(it == moduleInputs.end()) {
                sendError(server, "Unknown input: " + name);
                return;
            }

            if(it->type != InputType::DIGITAL) {
                sendError(server, "Only digital inputs are supported");
                return;
            }

            vm.handleInput(name, value ? "1" : "0");

            const nlohmann::json reply = {
                {"status", "ok"},
                {"command", "set_input"},
                {"name", name},
                {"value", value},
            };
            server.sendMessage(reply.dump());
            return;
        }

        sendError(server, "Unknown command: " + command);
    } catch(const nlohmann::json::exception& e) {
        sendError(server, e.what());
    }
}

std::string readWholeFile(const std::string& fileName) {
    std::ifstream t(fileName);
    if(!t.is_open()) {
        return {};
    }
    return std::string((std::istreambuf_iterator<char>(t)),
                       std::istreambuf_iterator<char>());
}

int main(int argc, char* argv[]) {
    bool shouldEnd = false;
    uint32_t ledStringLength = 100;
    uint32_t idleTimeoutSeconds = 600;
    std::string socketPath = "/tmp/yalc_mcp.sock";
    std::string animationFile;

    for(int i = 1; i < argc; ++i){
        std::string arg = argv[i];

        if(arg == "--length") {
            if(i+1 < argc){
                ledStringLength = std::atoi(argv[++i]);
                std::cout << "Got length:" << ledStringLength << std::endl;
            }
        }
        else if(arg == "--socket") {
            if(i+1 < argc){
                socketPath = argv[++i];
            }
        }
        else if(arg == "--idle-timeout") {
            if(i+1 >= argc) {
                std::cerr << "--idle-timeout requires a value in seconds" << std::endl;
                return 1;
            }
            const std::string rawTimeout = argv[++i];
            if(rawTimeout.empty() || !std::all_of(rawTimeout.begin(), rawTimeout.end(), [](unsigned char ch) {
                return std::isdigit(ch) != 0;
            })) {
                std::cerr << "Invalid --idle-timeout value: " << rawTimeout << std::endl;
                return 1;
            }
            try {
                idleTimeoutSeconds = static_cast<uint32_t>(std::stoul(rawTimeout));
            } catch(const std::exception&) {
                std::cerr << "Invalid --idle-timeout value: " << rawTimeout << std::endl;
                return 1;
            }
        }
        else if(animationFile.empty()) {
            animationFile = arg;
        }
    }

    if(animationFile.empty()) {
        std::cerr << "Animation file path is required" << std::endl;
        return 1;
    }

    if(!std::filesystem::is_regular_file(animationFile)) {
        std::cerr << "Animation file does not exist: " << animationFile << std::endl;
        return 1;
    }

    const std::string animationCode = readWholeFile(animationFile);
    if(animationCode.find_first_not_of(" \t\r\n") == std::string::npos) {
        std::cerr << "Animation file is empty: " << animationFile << std::endl;
        return 1;
    }

    UnixSocketServer server(socketPath);
    if(!server.isListening()) {
        return 1;
    }
    std::println("Listening on Unix socket: {}", server.path());

    Time time;
    MemoryDisplay memoryDisplay(ledStringLength);
    OutputCapture outputCapture;
    AnimationEngine vm(memoryDisplay);
    vm.setOutputHandlers(&outputCapture, onVmStdout, onVmError);

    vm.init();
    vm.createAnimation(animationCode);
    auto moduleName = vm.getModuleName();
    std::cout << "Module name is: " << moduleName << std::endl;
    auto moduleParameters = vm.getParameters();
    std::cout << "Module parameters[" << moduleParameters.size() << "]:" << std::endl;
    for(const auto& parameter: moduleParameters) {
        std::cout << "Paramter name: " << parameter.name << ", defaultValue: " << parameter.defaultValue << std::endl;
    }

    auto moduleInputs = vm.getInputs();
    std::cout << "Module inputs[" << moduleInputs.size() << "]:" << std::endl;
    for(const auto& input: moduleInputs){
        std::cout << "Input name:" << input.name << std::endl;
    }

    auto iteration = 0u;
    auto iterationsToGo = 0u;
    nlohmann::json recordedFrames = nlohmann::json::array();
    // Use steady_clock so wall-clock adjustments cannot trigger early exit.
    auto lastActivity = std::chrono::steady_clock::now();
    const auto idleTimeout = std::chrono::seconds(idleTimeoutSeconds);

    while(!shouldEnd) {
        while(auto raw = server.receiveMessage()) {
            lastActivity = std::chrono::steady_clock::now();
            handlePacket(server, *raw, vm, moduleParameters, moduleInputs, iterationsToGo, recordedFrames);
        }

        auto diff = Duration(33333);
        if(iterationsToGo) {
            vm.periodic(diff);

            auto to_text = [](const auto& led){ return std::format("0x{:02x}{:02x}{:02x}", led.data[0], led.data[1], led.data[2]); };
            nlohmann::json leds = memoryDisplay.getPixels() | std::views::transform(to_text) | std::ranges::to<std::vector>();

            recordedFrames.push_back({
                {"iteration", iteration},
                {"leds", std::move(leds)},
                {"stdout", std::exchange(outputCapture.stdoutBuf, {})},
                {"stderr", std::exchange(outputCapture.stderrBuf, {})},
            });

            --iterationsToGo;
            ++iteration;

            if(iterationsToGo == 0) {
                const nlohmann::json reply = {
                    {"status", "ok"},
                    {"command", "run"},
                    {"iterations", recordedFrames.size()},
                    {"frames", std::move(recordedFrames)},
                };
                server.sendMessage(reply.dump());
                recordedFrames = nlohmann::json::array();
                lastActivity = std::chrono::steady_clock::now();
            }
        } else if(idleTimeoutSeconds > 0 && std::chrono::steady_clock::now() - lastActivity >= idleTimeout) {
            std::println("Idle timeout ({}s) reached. Exiting.", idleTimeoutSeconds);
            break;
        }

    }

    return 0;
}