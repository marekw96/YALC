#pragma once

#include "../../pythonAnimations/AnimationEngine.hpp"
#include "../../pythonAnimations/Parameter.hpp"
#include "MemoryDisplay.hpp"

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

struct OutputCapture {
    std::string stdoutBuf;
    std::string stderrBuf;
};

enum class RunMode {
    Run,
    Skip,
};

struct ApplicationContext {
    MemoryDisplay& display;
    AnimationEngine<MemoryDisplay>& vm;
    OutputCapture& outputCapture;
    std::string animationFile;
    std::string moduleName;
    std::vector<ParameterDescription> moduleParameters;
    std::vector<InputDescription> moduleInputs;
    uint32_t iteration = 0;
    uint32_t iterationsToGo = 0;
    RunMode runMode = RunMode::Run;
    nlohmann::json recordedFrames = nlohmann::json::array();
    bool animationLoaded = false;
    bool shouldEnd = false;
};
