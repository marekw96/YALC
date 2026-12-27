#pragma once

extern "C" {
    #include "port/micropython_embed.h"
    #include "py_implementation/embed_micropython/modules/leds/YALC_VMHooks.h"
}
#include "../pythonAnimations/YALCAnimation.py.hpp"
#include "Time.hpp"
#include <cstddef>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "../pythonAnimations/Parameter.hpp"

template <typename Display, size_t HeapSize = 32 * 1024>
class AnimationEngine {
    public:
        AnimationEngine(Display& display)
            : display(display)
            , stackTop(__builtin_frame_address(0))
        {
            initHooks();
        }

        using OutputCallback = void (*)(void* ctx, const char* str, size_t len);

        AnimationEngine(const AnimationEngine&) = delete;
        AnimationEngine& operator=(const AnimationEngine&) = delete;

        ~AnimationEngine() {
            deinit();
        }

        // Set callbacks for VM stdout and uncaught exception output; nullptr falls back to platform stdout.
        void setOutputHandlers(void* ctx, OutputCallback onStdout, OutputCallback onError) {
            hooks.output_ctx = ctx;
            hooks.on_stdout = onStdout;
            hooks.on_error = onError;
        }

        void deinit() {
            if(initDone) {
                mp_embed_deinit_ctx(vmCtx.get());
                initDone = false;
            }
        }

        void init(){
            printf("[AnimationEngine]heap size %zu\n", HeapSize);
            if(initDone) {
                return;
            }
            if(!vmCtx) {
                vmCtx = std::make_unique<mp_embed_ctx_t>();
            }
            if(!heap) {
                heap = std::make_unique<char[]>(HeapSize);
            }
            std::memset(heap.get(), 0, HeapSize);

            mp_embed_init_ctx(vmCtx.get(), heap.get(), HeapSize, stackTop);
            mp_embed_set_user_data(vmCtx.get(), &hooks);

            execYALCAnimationBaseClass();

            initDone = true;
        }

        bool changeAnimation(const std::string& code) {
            deinit();
            init();
            moduleName.clear();
            parameters.clear();
            inputs.clear();
            return createAnimation(code);
        }

        void periodic(Duration diff) {
            this->exec(std::string("currentAnimation.periodic(" + std::to_string(diff.asMicroseconds()) + ")"));
        }

        bool createAnimation(const std::string& code) {
            if(!this->exec(code)) {
                return false;
            }
            return this->exec("currentAnimation = create()");
        }

        const std::string getModuleName() {
            this->exec("leds.set_module_name(currentAnimation.name())");
            return moduleName;
        }

        const std::vector<ParameterDescription> getParameters() {
            parameters.clear();
            this->exec("currentAnimation.registerParameters()");
            return parameters;
        }

        const std::vector<InputDescription> getInputs() {
            inputs.clear();
            this->exec("currentAnimation.registerInputs()");
            return inputs;
        }

        void setColorParameterValue(const std::string& name, const std::string& value) {
            std::string colorPython = std::string("[0x") + value.substr(0, 2) + ", 0x" + value.substr(2,2) + ", 0x" + value.substr(4,2) + "]";
            std::string cmd = std::string("currentAnimation.setParameter('") + name + "', " + colorPython + ")";
            this->exec(cmd);
        }

        void handleInput(const std::string& name, const std::string& value){
            std::string cmd = std::string("currentAnimation.handleInput('") + name + "', " + value + ")";
            this->exec(cmd);
        }

        void _setModuleName(const char* name) {
            moduleName = name;
        }

        void _addColorParameter(const char* name, const char* defaultValue) {
            ParameterDescription param;
            param.type = ParameterType::Color;
            param.name = name;
            param.defaultValue = defaultValue;
            param.value = defaultValue;
            parameters.push_back(param);
        }

        void _addInput(const char* name, int type) {
            InputDescription input;

            if(type == static_cast<int>(InputType::RAW))
                input.type = InputType::RAW;
            else if(type == static_cast<int>(InputType::DIGITAL))
                input.type = InputType::DIGITAL;
            else if(type == static_cast<int>(InputType::ANALOG))
                input.type = InputType::ANALOG;
            else
                input.type = InputType::INVALID;

            input.name = name;
            inputs.push_back(input);
            printf("[VM]%s %d\n", name, type);
        }

    private:

        void initHooks() {
            hooks.engine = this;
            hooks.get_number_of_pixels = [](void* eng) -> int {
                return static_cast<int>(static_cast<AnimationEngine*>(eng)->display.ledsCount());
            };
            hooks.set_module_name = [](void* eng, const char* name) -> void {
                static_cast<AnimationEngine*>(eng)->_setModuleName(name);
            };
            hooks.register_color_parameter = [](void* eng, const char* name, const char* defaultValue) -> void {
                static_cast<AnimationEngine*>(eng)->_addColorParameter(name, defaultValue);
            };
            hooks.set_pixel = [](void* eng, int id, int r, int g, int b) -> void {
                static_cast<AnimationEngine*>(eng)->display.setPixel(id, r, g, b);
            };
            hooks.register_input = [](void* eng, const char* name, int type) -> void {
                static_cast<AnimationEngine*>(eng)->_addInput(name, type);
            };
        }

        void execYALCAnimationBaseClass(){
            this->exec(YALCAnimation_py);
        }

        bool exec(const std::string& code) {
            return yalc_vm_exec_str_ctx(vmCtx.get(), code.c_str()) == 0;
        }


        Display& display;
        void* stackTop = nullptr;
        bool initDone = false;
        std::unique_ptr<char[]> heap;
        std::unique_ptr<mp_embed_ctx_t> vmCtx;
        YALC_VMHooks hooks{};
        std::string moduleName;
        std::vector<ParameterDescription> parameters;
        std::vector<InputDescription> inputs;
};
