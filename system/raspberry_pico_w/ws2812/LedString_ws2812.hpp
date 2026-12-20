#pragma once

#include "ColorOrder.hpp"
#include "ws2812/ws2812.hpp"
#include "Time.hpp"

struct ColorModifiers {
    uint8_t r = 100;
    uint8_t g = 100;
    uint8_t b = 100;
};

class LedString_ws2812 {
    public:
        LedString_ws2812(uint32_t pin, uint32_t pixelsNum, ColorOrder colorConfig);

        void init();
        void update();
        void forceUpdate();

        //YALC specyfic functions
        uint64_t ledsCount() const;
        ColorOrder colorOrder() const;
        void setColors(uint32_t startPixel, uint8_t* data, uint32_t numberOfPixels);
        void setPixel(uint32_t pixel, uint8_t r, uint8_t g, uint8_t b);
        void setBrightness(uint8_t newValue);
        void refresh();
        void setColorModifiers(ColorModifiers modifiers);
        ColorModifiers getColorModifiers() const;

    private:
        WS2812 leds;
        TimePoint lastUpdate;
        ColorOrder colorConfig;
        uint8_t brightness = 100;
        ColorModifiers modifiers;
};