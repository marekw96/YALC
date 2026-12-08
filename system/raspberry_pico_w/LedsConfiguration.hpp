#pragma once

#include "Application.hpp"
#include "Common.hpp"
#include <array>
#include <string>

enum class LedColorConfig {
    RGB,
    RBG,
    GRB,
    GBR,
    BRG,
    BGR
};

inline constexpr std::array<LedColorConfig, 6> ALL_LED_COLOR_CONFIGS{
    LedColorConfig::RGB,
    LedColorConfig::RBG,
    LedColorConfig::GRB,
    LedColorConfig::GBR,
    LedColorConfig::BRG,
    LedColorConfig::BGR
};

const char* to_char(LedColorConfig val);
YALC::ColorOrder to_colorOrder(LedColorConfig val);
LedColorConfig parseColorConfig(const std::string& val, LedColorConfig fallback = LedColorConfig::RGB);

struct LedConfig {
    uint32_t length;
    LedColorConfig colorConfig;
};

class LedsConfiguration {
public:
    LedsConfiguration(Application& app);
    bool init();

    uint32_t getPixelsFor(uint32_t pin);
    void setPixelsFor(uint32_t pin, uint32_t value);
    void setColorConfigFor(uint32_t pin, LedColorConfig value);

    uint32_t getNumberOfPins() const;
    LedColorConfig getColorConfig(uint32_t pin);

private:
    void storeConfig();
    Application& app;

    LedConfig leds[2];
};