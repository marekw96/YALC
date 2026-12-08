#include "LedsConfiguration.hpp"

namespace {

struct ColorConfigMapping {
    LedColorConfig config;
    const char* name;
    YALC::ColorOrder order;
};

constexpr std::array<ColorConfigMapping, 6> kColorConfigMappings{{
    {LedColorConfig::RGB, "RGB", YALC::ColorOrder::RGB},
    {LedColorConfig::RBG, "RBG", YALC::ColorOrder::RBG},
    {LedColorConfig::GRB, "GRB", YALC::ColorOrder::GRB},
    {LedColorConfig::GBR, "GBR", YALC::ColorOrder::GBR},
    {LedColorConfig::BRG, "BRG", YALC::ColorOrder::BRG},
    {LedColorConfig::BGR, "BGR", YALC::ColorOrder::BGR},
}};

void parsePinLine(const std::string& line, LedConfig& out)
{
    auto splitPoint = line.find(",");
    if(splitPoint == std::string::npos){
        out.length = std::stoi(line);
    }
    else{
        out.length = std::stoi(line);
        out.colorConfig = parseColorConfig(line.substr(splitPoint + 1), LedColorConfig::RGB);
    }
}

} // namespace

LedsConfiguration::LedsConfiguration(Application &app)
    :app(app), leds{{0, LedColorConfig::GRB}, {100, LedColorConfig::GRB}}
{
}

bool LedsConfiguration::init()
{
    auto cfg = app.storage->read_string("cfg/leds");

    if(cfg.empty()) {
        storeConfig();
        return true;
    }

    printf("[LedsConfiguration]init: %s\n", cfg.c_str());
    auto findNewLine = cfg.find("\n");

    parsePinLine(cfg.substr(0, findNewLine), leds[0]);
    printf("[LedsConfiguration] 0 -> %d, %s\n", leds[0].length, to_char(leds[0].colorConfig));

    if(findNewLine != std::string::npos) {
        parsePinLine(cfg.substr(findNewLine + 1), leds[1]);
    }
    printf("[LedsConfiguration] 1 -> %d, %s\n", leds[1].length, to_char(leds[1].colorConfig));

    return true;
}

uint32_t LedsConfiguration::getPixelsFor(uint32_t pin)
{
    //printf("[LedsConfiguration]getPixelsFor %d: %d\n", pin, leds[pin].length);
    return leds[pin].length;
}

void LedsConfiguration::setPixelsFor(uint32_t pin, uint32_t value)
{
    leds[pin].length = value;
    printf("[LedsConfiguration]setPixelsFor %d %d\n", pin, leds[pin].length);
    storeConfig();
}

void LedsConfiguration::setColorConfigFor(uint32_t pin, LedColorConfig value)
{
    leds[pin].colorConfig = value;
    printf("[LedsConfiguration]setColorConfigFor %d %s\n", pin, to_char(leds[pin].colorConfig));
    storeConfig();
}

uint32_t LedsConfiguration::getNumberOfPins() const
{
    return 2;
}

LedColorConfig LedsConfiguration::getColorConfig(uint32_t pin)
{
    return leds[pin].colorConfig;
}

void LedsConfiguration::storeConfig()
{
    std::string txt = std::to_string(leds[0].length) + std::string(",") + std::string(to_char(leds[0].colorConfig)) + "\n"
                      + std::to_string(leds[1].length) + std::string(",") + std::string(to_char(leds[1].colorConfig)) ;
    app.storage->store("cfg/leds", txt);
}

const char * to_char(LedColorConfig val)
{
    for(const auto& entry : kColorConfigMappings) {
        if(entry.config == val) {
            return entry.name;
        }
    }
    return "?";
}

YALC::ColorOrder to_colorOrder(LedColorConfig val)
{
    for(const auto& entry : kColorConfigMappings) {
        if(entry.config == val) {
            return entry.order;
        }
    }
    return YALC::ColorOrder::GRB;
}

LedColorConfig parseColorConfig(const std::string& val, LedColorConfig fallback)
{
    for(const auto& entry : kColorConfigMappings) {
        if(val == entry.name) {
            return entry.config;
        }
    }
    return fallback;
}
