#pragma once

#include "ColorOrder.hpp"
#include <cstdint>
#include <SFML/Graphics.hpp>
#include <vector>

class SFMLDisplay {
public:
    SFMLDisplay(int pixels, int width, int height, uint32_t wrapLeds);
    void periodic();
    bool isOk();

    //Methods from interface
    uint64_t ledsCount() const;
    ColorOrder colorOrder() const;
    void setColors(uint32_t startPixel, uint8_t* data, uint32_t numberOfPixels);
    void setPixel(uint32_t pixel, uint8_t r, uint8_t g, uint8_t b);

private:
    struct PixelData8Bit {
        uint8_t data[3] = {0};
    };

    std::vector<PixelData8Bit> pixels;
    int width;
    int height;
    uint32_t wrapLeds;


    sf::RenderWindow window;

    void drawPixels();
};