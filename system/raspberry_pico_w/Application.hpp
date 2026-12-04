#pragma once

#include "Storage.hpp"


class InternetManager;
class EffectsManager;
class Storage;
class LedsConfiguration;
class InputManager;
class MqttManager;
struct Application;

template <typename A, typename B>
class LedStringCombined;

#include "../pythonAnimations/AnimationEngine.hpp"
#include "ws2812/LedString_ws2812.hpp"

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

#include "ws2812/LedStringCombined.hpp"

void saveApplicationState(Application& app);

void readApplicationState(Application& app);