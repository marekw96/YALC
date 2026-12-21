#include <iostream>

#include <fstream>
#include <string>

#include <cstdint>
#include "Time.hpp"
#include "../../pythonAnimations/AnimationEngine.hpp"
#include "MemoryDisplay.hpp"
#include <print>

std::string readWholeFile(std::string fileName) {
    std::ifstream t(fileName);
    std::string str((std::istreambuf_iterator<char>(t)),
                 std::istreambuf_iterator<char>());

    return str;
}

int main(int argc, char* argv[]) {
    bool shouldEnd = false;
    uint32_t ledStringLength = 100;

    if(argc <= 1){
        std::cerr << "Pass animation file name" << std::endl;
        return 1;
    }

    for(int i = 1; i < argc; ++i){
        std::string arg = argv[i];

        if(arg == "--length") {
            if(i+1 < argc){
                ledStringLength = std::atoi(argv[i+1]);
                std::cout << "Got length:" << ledStringLength << std::endl;
            }
        }
    }


    Time time;
    MemoryDisplay memoryDisplay(ledStringLength);

    auto* vm = new AnimationEngine(memoryDisplay);

    vm->init();
    vm->createAnimation(readWholeFile(argv[1]));
    auto moduleName = vm->getModuleName();
    std::cout << "Module name is: " << moduleName << std::endl;
    auto moduleParameters = vm->getParameters();
    std::cout << "Module parameters[" << moduleParameters.size() << "]:" << std::endl;
    for(const auto& parameter: moduleParameters) {
        std::cout << "Paramter name: " << parameter.name << ", defaultValue: " << parameter.defaultValue << std::endl;
    }

    auto moduleInputs = vm->getInputs();
    std::cout << "Module inputs[" << moduleInputs.size() << "]:" << std::endl;
    for(const auto& input: moduleInputs){
        std::cout << "Input name:" << input.name << std::endl;
    }

    auto iterations = 100;
    auto iteration = 0u;

    while(iterations) {
        auto diff = Duration(33333);
        vm->periodic(diff);

        std::print("Iteration {}:", iteration);
        for(const auto& led: memoryDisplay.getPixels())
            std::print("0x{:02x}{:02x}{:02x} ", led.data[0], led.data[1], led.data[2]);
        std::println("");

        if(shouldEnd)
            break;

        --iterations;
        ++iteration;
    }

    delete vm;

    return 0;
}