#pragma once

#include "ColorOrder.hpp"
#include <cstdint>
#include <vector>

class MemoryDisplay {
public:
    struct PixelData8Bit {
        uint8_t data[3] = {0};
    };

    explicit MemoryDisplay(uint32_t pixels);

    uint64_t ledsCount() const;
    ColorOrder colorOrder() const;
    void setColors(uint32_t startPixel, uint8_t* data, uint32_t numberOfPixels);
    void setPixel(uint32_t pixel, uint8_t r, uint8_t g, uint8_t b);
    void clear();
    const std::vector<PixelData8Bit>& getPixels() const;

private:
    std::vector<PixelData8Bit> pixels;
};
