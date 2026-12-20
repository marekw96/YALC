#pragma once

#include "Application.hpp"
#include <algorithm>
#include "MqttManager.hpp"

template <typename A, typename B>
class LedStringCombined {
public:
    LedStringCombined(A& a, B& b, Application& app) : a(a), b(b), app(app) {}
    void init() {
        a.init();
        b.init();

        setBrightness(app.storage->read_uint32_t("/cfg/brightness"));
    }

    void update() {
        a.update();
        b.update();
    }

    void forceUpdate() {
        a.forceUpdate();
        b.forceUpdate();
    }

    void refresh() {
        a.refresh();
        b.refresh();
    }

    uint64_t ledsCount() const {
        return a.ledsCount() + b.ledsCount();
    }

    void setPixel(uint32_t pixel, uint8_t red, uint8_t green, uint8_t blue) {
        //python animations for now only sets one pixel at time.
        //In future it needs to be done better!

        if(pixel < a.ledsCount()) {
            a.setPixel(pixel, red, green, blue);
        }
        else if(pixel < a.ledsCount() + b.ledsCount()) {
            b.setPixel(pixel - a.ledsCount(), red, green, blue);
        }
    }

    void setColors(uint32_t startPixel, uint8_t* data, uint32_t numberOfPixels) {
        //python animations for now only sets one pixel at time.
        //In future it needs to be done better!

        if(startPixel < a.ledsCount()) {
            a.setColors(startPixel, data, numberOfPixels);
        }
        else if(startPixel < a.ledsCount() + b.ledsCount()) {
            b.setColors(startPixel - a.ledsCount(), data, numberOfPixels);
        }
        //drop otherwise
    }

    void setBrightness(uint8_t v){
        v = std::clamp(v, static_cast<uint8_t>(0), static_cast<uint8_t>(100));
        printf("[LedStringCombined]setBrightness %d -> %d\n", brighntess, v);
        brighntess = v;
        a.setBrightness(v);
        b.setBrightness(v);

        app.storage->store("/cfg/brightness", brighntess);

        if(app.isAnimationEnabled){
            app.mqttManager->publishEnabled();
        }
    }

    uint8_t getBrightness() const {
        return brighntess;
    }

    auto getColorModifiers(uint32_t id) const {
        if(id == 0)
            return a.getColorModifiers();
        else
            return b.getColorModifiers();
    }

    void setColorModifiers(uint32_t id, auto colorModifiers) const {
        if(id == 0)
            return a.setColorModifiers(colorModifiers);
        else
            return b.setColorModifiers(colorModifiers);
    }
private:
    A& a;
    B& b;

    Application& app;
    uint8_t brighntess = 100;
};