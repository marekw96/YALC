#include "ReloadScriptCommand.hpp"

#include "CommandHelpers.hpp"

#include <string>
#include <utility>

std::string_view ReloadScriptCommand::name() const {
    return "reload_script";
}

std::optional<nlohmann::json> ReloadScriptCommand::handle(ApplicationContext& ctx, const nlohmann::json& /*msg*/) const {
    if(ctx.iterationsToGo > 0) {
        return makeErrorResponse("Cannot reload script while run is in progress");
    }

    std::string animationCode;
    std::string errorMessage;
    if(!loadAnimationFile(ctx.animationFile, animationCode, errorMessage)) {
        return makeErrorResponse(errorMessage);
    }

    ctx.display.clear();
    ctx.iteration = 0;
    ctx.recordedFrames = nlohmann::json::array();
    ctx.outputCapture.stdoutBuf.clear();
    ctx.outputCapture.stderrBuf.clear();
    ctx.moduleName.clear();
    ctx.moduleParameters.clear();
    ctx.moduleInputs.clear();

    if(!ctx.vm.changeAnimation(animationCode)) {
        ctx.animationLoaded = false;
        return nlohmann::json{
            {"status", "error"},
            {"command", "reload_script"},
            {"message", "Failed to load animation script"},
            {"stdout", std::exchange(ctx.outputCapture.stdoutBuf, {})},
            {"stderr", std::exchange(ctx.outputCapture.stderrBuf, {})},
        };
    }

    ctx.moduleName = ctx.vm.getModuleName();
    ctx.moduleParameters = ctx.vm.getParameters();
    ctx.moduleInputs = ctx.vm.getInputs();
    ctx.animationLoaded = true;

    return nlohmann::json{
        {"status", "ok"},
        {"command", "reload_script"},
        {"module_name", ctx.moduleName},
        {"parameter_count", ctx.moduleParameters.size()},
        {"input_count", ctx.moduleInputs.size()},
        {"stdout", std::exchange(ctx.outputCapture.stdoutBuf, {})},
        {"stderr", std::exchange(ctx.outputCapture.stderrBuf, {})},
    };
}
