#include <iostream>

#include <string>

#include <cstdint>
#include <cstdio>
#include "ApplicationContext.hpp"
#include "Time.hpp"
#include "../../pythonAnimations/AnimationEngine.hpp"
#include "MemoryDisplay.hpp"
#include "UnixSocketServer.hpp"
#include "commands/CommandDispatcher.hpp"
#include "commands/CommandHelpers.hpp"
#include "commands/GetInputsCommand.hpp"
#include "commands/GetParametersCommand.hpp"
#include "commands/ReloadScriptCommand.hpp"
#include "commands/QuitCommand.hpp"
#include "commands/RunCommand.hpp"
#include "commands/SetInputCommand.hpp"
#include "commands/SetParameterCommand.hpp"
#include "commands/SkipCommand.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <format>
#include <memory>
#include <nlohmann/json.hpp>
#include <print>
#include <ranges>
#include <utility>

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

int main(int argc, char* argv[]) {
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

    std::string animationCode;
    std::string loadError;
    if(!loadAnimationFile(animationFile, animationCode, loadError)) {
        std::cerr << loadError << std::endl;
        return 1;
    }

    Time time;
    MemoryDisplay memoryDisplay(ledStringLength);
    OutputCapture outputCapture;
    AnimationEngine vm(memoryDisplay);
    vm.setOutputHandlers(&outputCapture, onVmStdout, onVmError);

    vm.init();
    if(!vm.createAnimation(animationCode)) {
        std::cerr << "Failed to load animation script: " << animationFile << std::endl;
        return 1;
    }

    // Bind only after the script loads so failed starts leave existing sockets untouched.
    UnixSocketServer server(socketPath);
    if(!server.isListening()) {
        return 1;
    }
    std::println("Listening on Unix socket: {}", server.path());
    auto moduleName = vm.getModuleName();
    std::cout << "Module name is: " << moduleName << std::endl;

    ApplicationContext ctx{
        .display = memoryDisplay,
        .vm = vm,
        .outputCapture = outputCapture,
        .animationFile = animationFile,
        .moduleName = moduleName,
        .moduleParameters = vm.getParameters(),
        .moduleInputs = vm.getInputs(),
        .animationLoaded = true,
    };

    std::cout << "Module parameters[" << ctx.moduleParameters.size() << "]:" << std::endl;
    for(const auto& parameter : ctx.moduleParameters) {
        std::cout << "Paramter name: " << parameter.name << ", defaultValue: " << parameter.defaultValue << std::endl;
    }

    std::cout << "Module inputs[" << ctx.moduleInputs.size() << "]:" << std::endl;
    for(const auto& input : ctx.moduleInputs) {
        std::cout << "Input name:" << input.name << std::endl;
    }

    CommandDispatcher dispatcher;
    dispatcher.registerCommand(std::make_unique<RunCommand>());
    dispatcher.registerCommand(std::make_unique<SkipCommand>());
    dispatcher.registerCommand(std::make_unique<GetParametersCommand>());
    dispatcher.registerCommand(std::make_unique<SetParameterCommand>());
    dispatcher.registerCommand(std::make_unique<GetInputsCommand>());
    dispatcher.registerCommand(std::make_unique<SetInputCommand>());
    dispatcher.registerCommand(std::make_unique<ReloadScriptCommand>());
    dispatcher.registerCommand(std::make_unique<QuitCommand>());

    // Use steady_clock so wall-clock adjustments cannot trigger early exit.
    auto lastActivity = std::chrono::steady_clock::now();
    const auto idleTimeout = std::chrono::seconds(idleTimeoutSeconds);

    while(!ctx.shouldEnd) {
        while(auto raw = server.receiveMessage()) {
            lastActivity = std::chrono::steady_clock::now();
            if(auto reply = dispatcher.dispatch(ctx, *raw)) {
                server.sendMessage(reply->dump());
            }
            if(ctx.shouldEnd) {
                break;
            }
        }
        if(ctx.shouldEnd) {
            break;
        }

        auto diff = Duration(33333);
        if(ctx.iterationsToGo) {
            ctx.vm.periodic(diff);

            nlohmann::json frame = {
                {"iteration", ctx.iteration},
                {"stdout", std::exchange(ctx.outputCapture.stdoutBuf, {})},
                {"stderr", std::exchange(ctx.outputCapture.stderrBuf, {})},
            };

            if(ctx.runMode == RunMode::Run) {
                auto to_text = [](const auto& led){ return std::format("0x{:02x}{:02x}{:02x}", led.data[0], led.data[1], led.data[2]); };
                nlohmann::json leds = ctx.display.getPixels() | std::views::transform(to_text) | std::ranges::to<std::vector>();
                frame["leds"] = std::move(leds);
            }

            ctx.recordedFrames.push_back(std::move(frame));

            --ctx.iterationsToGo;
            ++ctx.iteration;

            if(ctx.iterationsToGo == 0) {
                const nlohmann::json reply = {
                    {"status", "ok"},
                    {"command", ctx.runMode == RunMode::Run ? "run" : "skip"},
                    {"iterations", ctx.recordedFrames.size()},
                    {"frames", std::move(ctx.recordedFrames)},
                };
                server.sendMessage(reply.dump());
                ctx.recordedFrames = nlohmann::json::array();
                lastActivity = std::chrono::steady_clock::now();
            }
        } else if(idleTimeoutSeconds > 0 && std::chrono::steady_clock::now() - lastActivity >= idleTimeout) {
            std::println("Idle timeout ({}s) reached. Exiting.", idleTimeoutSeconds);
            break;
        }

    }

    return 0;
}