#include "MemoryDisplay.hpp"

MemoryDisplay::MemoryDisplay(uint32_t pixels)
    : pixels(pixels)
{
}

uint64_t MemoryDisplay::ledsCount() const
{
    return pixels.size();
}

ColorOrder MemoryDisplay::colorOrder() const
{
    return ColorOrder::RGB;
}

void MemoryDisplay::setColors(uint32_t startPixel, uint8_t* data, uint32_t numberOfPixels)
{
    if (startPixel >= pixels.size()) {
        return;
    }

    for (uint32_t i = 0; i < numberOfPixels; ++i) {
        if (startPixel + i >= pixels.size()) {
            break;
        }
        pixels[startPixel + i].data[0] = data[i * 3 + 0];
        pixels[startPixel + i].data[1] = data[i * 3 + 1];
        pixels[startPixel + i].data[2] = data[i * 3 + 2];
    }
}

void MemoryDisplay::setPixel(uint32_t pixel, uint8_t r, uint8_t g, uint8_t b)
{
    if (pixel >= pixels.size()) {
        return;
    }
    pixels[pixel].data[0] = r;
    pixels[pixel].data[1] = g;
    pixels[pixel].data[2] = b;
}

void MemoryDisplay::clear()
{
    for (auto& pixel : pixels) {
        pixel.data[0] = 0;
        pixel.data[1] = 0;
        pixel.data[2] = 0;
    }
}

const std::vector<MemoryDisplay::PixelData8Bit>& MemoryDisplay::getPixels() const
{
    return pixels;
}
