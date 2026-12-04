#include "ws2812/ws2812.hpp"
#include "ws2812.pio.h"
#include <algorithm>

namespace {
// Gamma 2.2 perceptual brightness LUT mapping 0..100% -> 0..256 scale factor.
// Non-zero levels clamp to at least 1/256 so 1..9% remain dimly visible on 8-bit LEDs.
constexpr uint16_t kGammaBrightnessLut[101] = {
      0,   1,   1,   1,   1,   1,   1,   1,   1,   1,
      2,   2,   2,   3,   3,   4,   5,   5,   6,   7,
      7,   8,   9,  10,  11,  12,  13,  14,  16,  17,
     18,  19,  21,  22,  24,  25,  27,  29,  30,  32,
     34,  36,  38,  40,  42,  44,  46,  49,  51,  53,
     56,  58,  61,  63,  66,  69,  71,  74,  77,  80,
     83,  86,  89,  93,  96,  99, 103, 106, 110, 113,
    117, 121, 124, 128, 132, 136, 140, 144, 148, 152,
    157, 161, 165, 170, 174, 179, 184, 188, 193, 198,
    203, 208, 213, 218, 223, 229, 234, 239, 245, 250,
    256
};

inline uint32_t scaleChannel(uint32_t channel, uint16_t factor) {
    return ((channel * factor + 128) >> 8) & 0xFF;
}
}

//#define DEBUG

#ifdef DEBUG
#include <stdio.h>
#include "ws2812.hpp"
#endif

WS2812::WS2812(uint pin, uint length, PIO pio, uint sm)  {
    initialize(pin, length, pio, sm, NONE, GREEN, RED, BLUE);
}

WS2812::WS2812(uint pin, uint length, PIO pio, uint sm, DataFormat format) {
    switch (format) {
        case FORMAT_RGB:
            initialize(pin, length, pio, sm, NONE, RED, GREEN, BLUE);
            break;
        case FORMAT_GRB:
            initialize(pin, length, pio, sm, NONE, GREEN, RED, BLUE);
            break;
        case FORMAT_WRGB:
            initialize(pin, length, pio, sm, WHITE, RED, GREEN, BLUE);
            break;
    }
}

WS2812::WS2812(uint pin, uint length, PIO pio, uint sm, DataByte b1, DataByte b2, DataByte b3) {
    initialize(pin, length, pio, sm, b1, b1, b2, b3);
}

WS2812::WS2812(uint pin, uint length, PIO pio, uint sm, DataByte b1, DataByte b2, DataByte b3, DataByte b4) {
    initialize(pin, length, pio, sm, b1, b2, b3, b4);
}

WS2812::~WS2812() {

}

void WS2812::initialize(uint pin, uint length, PIO pio, uint sm, DataByte b1, DataByte b2, DataByte b3, DataByte b4) {
    this->pin = pin;
    this->length = length;
    this->pio = pio;
    this->sm = sm;
    this->data = new uint32_t[length];
    this->bytes[0] = b1;
    this->bytes[1] = b2;
    this->bytes[2] = b3;
    this->bytes[3] = b4;
    uint offset = pio_add_program(pio, &ws2812_program);
    uint bits = (b1 == NONE ? 24 : 32);
    #ifdef DEBUG
    printf("WS2812 / Initializing SM %u with offset %X at pin %u and %u data bits...\n", sm, offset, pin, bits);
    #endif
    ws2812_program_init(pio, sm, offset, pin, 800000, bits);
}

uint32_t WS2812::convertData(uint32_t rgbw) {
    return rgbw << 8;
}

void WS2812::setPixelColor(uint index, uint32_t color) {
    if (index < length) {
        data[index] = convertData(color);
    }
}

void WS2812::setPixelColor(uint index, uint8_t red, uint8_t green, uint8_t blue) {
    setPixelColor(index, RGB(red, green, blue));
}

void WS2812::setPixelColor(uint index, uint8_t red, uint8_t green, uint8_t blue, uint8_t white) {
    setPixelColor(index, RGBW(red, green, blue, white));
}

void WS2812::fill(uint32_t color) {
    fill(color, 0, length);
}

void WS2812::fill(uint32_t color, uint first) {
    fill(color, first, length-first);
}

void WS2812::fill(uint32_t color, uint first, uint count) {
    uint last = (first + count);
    if (last > length) {
        last = length;
    }
    color = convertData(color);
    for (uint i = first; i < last; i++) {
        data[i] = color;
    }
}

uint32_t WS2812::applyBrightness(uint32_t word) const {
    if (brightnessFactor == 256) {
        return word;
    }
    if (brightnessFactor == 0) {
        return 0;
    }

    uint32_t b3 = scaleChannel((word >> 24) & 0xFF, brightnessFactor);
    uint32_t b2 = scaleChannel((word >> 16) & 0xFF, brightnessFactor);
    uint32_t b1 = scaleChannel((word >> 8) & 0xFF, brightnessFactor);
    uint32_t b0 = scaleChannel(word & 0xFF, brightnessFactor);
    return (b3 << 24) | (b2 << 16) | (b1 << 8) | b0;
}

void WS2812::setBrightness(uint8_t brightness) {
    uint8_t clamped = std::min<uint8_t>(brightness, 100);
    brightnessFactor = kGammaBrightnessLut[clamped];
}

void WS2812::refresh() {
    show();
}

void WS2812::show() {
    #ifdef DEBUG
    for (uint i = 0; i < length; i++) {
        printf("WS2812 / Put data: %08X\n", applyBrightness(data[i]));
    }
    #endif
    for (uint i = 0; i < length; i++) {
        pio_sm_put_blocking(pio, sm, applyBrightness(data[i]));
    }
}
uint WS2812::size() const
{
    return length;
}