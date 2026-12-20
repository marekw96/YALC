#include "ws2812/LedString_ws2812.hpp"
#include "LedString_ws2812.hpp"
#include <algorithm>
#include <stdio.h>

PIO PIN_PIO[] = {pio0, pio1};

namespace {
uint8_t applyModifier(uint8_t channel, uint8_t modifier)
{
    return static_cast<uint8_t>((static_cast<uint16_t>(channel) * modifier + 50) / 100);
}
}

LedString_ws2812::LedString_ws2812(uint32_t pin, uint32_t pixelsNum, ColorOrder colorConfig)
    : leds(pin, pixelsNum, PIN_PIO[pin], pin, WS2812::FORMAT_GRB), lastUpdate(Time{}.current())
{
    this->colorConfig = colorConfig;
}

void LedString_ws2812::init() {
    leds.fill(0);
}

void LedString_ws2812::update()
{
    auto now = Time{}.current();
    if((now - lastUpdate).asMiliseconds() > 33){
        leds.show();
        lastUpdate = now;
    }
}

void LedString_ws2812::forceUpdate()
{
    leds.show();
    lastUpdate = Time{}.current();
}

uint64_t LedString_ws2812::ledsCount() const
{
    return leds.size();
}

ColorOrder LedString_ws2812::colorOrder() const
{
    return colorConfig;
}

void LedString_ws2812::setColors(uint32_t startPixel, uint8_t *data, uint32_t numberOfPixels)
{
    for(uint32_t i = 0; i < numberOfPixels; ++i)
    {
        setPixel(startPixel + i, data[3*i + 0], data[3*i + 1], data[3*i + 2]);
    }
}

void LedString_ws2812::setPixel(uint32_t pixel, uint8_t r, uint8_t g, uint8_t b)
{
    r = applyModifier(r, modifiers.r);
    g = applyModifier(g, modifiers.g);
    b = applyModifier(b, modifiers.b);

    switch(colorConfig){
        case ColorOrder::RGB:
            return leds.setPixelColor(pixel, r, g, b);
        case ColorOrder::RBG:
            return leds.setPixelColor(pixel, r, b, g);
        case ColorOrder::GRB:
            return leds.setPixelColor(pixel, g, r, b);
        case ColorOrder::GBR:
            return leds.setPixelColor(pixel, g, b, r);
        case ColorOrder::BRG:
            return leds.setPixelColor(pixel, b, r, g);
        case ColorOrder::BGR:
            return leds.setPixelColor(pixel, b, g, r);
        default:
            return leds.setPixelColor(pixel, g, r, b);
    }
}

void LedString_ws2812::setBrightness(uint8_t newValue)
{
    brightness = std::min<uint8_t>(newValue, 100);
    leds.setBrightness(brightness);
    refresh();
}

void LedString_ws2812::refresh()
{
    leds.refresh();
    lastUpdate = Time{}.current();
}

void LedString_ws2812::setColorModifiers(ColorModifiers modifiers)
{
    this->modifiers.r = std::min<uint8_t>(modifiers.r, 100);
    this->modifiers.g = std::min<uint8_t>(modifiers.g, 100);
    this->modifiers.b = std::min<uint8_t>(modifiers.b, 100);
}

ColorModifiers LedString_ws2812::getColorModifiers() const
{
    return modifiers;
}
