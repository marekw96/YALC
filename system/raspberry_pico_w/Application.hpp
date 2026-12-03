#pragma once

#include "Storage.hpp"


class InternetManager;
class EffectsManager;
class Storage;
class LedsConfiguration;
class InputManager;
class MqttManager;
struct Application;

#include "../pythonAnimations/AnimationEngine.hpp"
#include "ws2812/LedString_ws2812.hpp"
#include "ws2812/LedStringCombined.hpp"

using EnableAnimationFunc = void(*)(Application&);
using DisableAnimationFunc = void(*)(Application&);

struct Application {
    InternetManager* internetManager;
    EffectsManager* effectsManager;
    Storage* storage;
    LedsConfiguration* ledsConfiguration;
    LedStringCombined<LedString_ws2812,LedString_ws2812>* display;
    AnimationEngine<LedStringCombined<LedString_ws2812,LedString_ws2812>>* animationEngine;
    InputManager* inputManager;
    MqttManager* mqttManager;

    bool shouldBeRebooted = false;
    bool isAnimationEnabled = true;

    EnableAnimationFunc enableAnimation;
    DisableAnimationFunc disableAnimation;
};

void saveApplicationState(Application& app);

void readApplicationState(Application& app);