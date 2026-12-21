#include <iostream>

#include <fstream>
#include <string>

#include <cstdint>
#include "Time.hpp"
#include "../../pythonAnimations/AnimationEngine.hpp"
#include "MemoryDisplay.hpp"
#include "UnixSocketServer.hpp"
#include <filesystem>
#include <nlohmann/json.hpp>
#include <print>

void handlePacket(UnixSocketServer& server, const std::string& raw) {
    try {
        const auto msg = nlohmann::json::parse(raw);
        std::println("Received JSON: {}", msg.dump());
        const nlohmann::json reply = {
            {"status", "ok"},
            {"received", msg},
        };
        server.sendMessage(reply.dump());
    } catch(const nlohmann::json::parse_error& e) {
        const nlohmann::json reply = {
            {"status", "error"},
            {"message", e.what()},
        };
        server.sendMessage(reply.dump());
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
        else if(animationFile.empty()) {
            animationFile = arg;
        }
    }

    if(animationFile.empty()) {
        std::cerr << "Animation file path is required" << std::endl;
        return 1;
    }

    UnixSocketServer server(socketPath);
    if(!server.isListening()) {
        return 1;
    }
    std::println("Listening on Unix socket: {}", server.path());

    Time time;
    MemoryDisplay memoryDisplay(ledStringLength);
    AnimationEngine vm(memoryDisplay);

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

    auto iterations = 100u;
    auto iteration = 0u;

    while(iterations && !shouldEnd) {
        while(auto raw = server.receiveMessage()) {
            handlePacket(server, *raw);
        }

        auto diff = Duration(33333);
        vm.periodic(diff);

        std::print("Iteration {}:", iteration);
        for(const auto& led: memoryDisplay.getPixels())
            std::print("0x{:02x}{:02x}{:02x} ", led.data[0], led.data[1], led.data[2]);
        std::println("");

        --iterations;
        ++iteration;
    }

    return 0;
}