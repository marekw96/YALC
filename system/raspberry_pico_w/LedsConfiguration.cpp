#include "LedsConfiguration.hpp"
#include "converts.hpp"
#include <array>
#include <eStringStream/stringstream.hpp>

namespace {

struct ColorConfigMapping {
    LedColorConfig config;
    const char* name;
    ColorOrder order;
};

constexpr std::array<ColorConfigMapping, 6> kColorConfigMappings{{
    {LedColorConfig::RGB, "RGB", ColorOrder::RGB},
    {LedColorConfig::RBG, "RBG", ColorOrder::RBG},
    {LedColorConfig::GRB, "GRB", ColorOrder::GRB},
    {LedColorConfig::GBR, "GBR", ColorOrder::GBR},
    {LedColorConfig::BRG, "BRG", ColorOrder::BRG},
    {LedColorConfig::BGR, "BGR", ColorOrder::BGR},
}};

void parseColorModifiers(std::string_view sv, ColorModifiers& out)
{
    auto firstComma = sv.find(',');
    if (firstComma == std::string_view::npos) {
        return;
    }
    auto secondComma = sv.find(',', firstComma + 1);
    if (secondComma == std::string_view::npos) {
        return;
    }

    auto r = to_uint32(sv.substr(0, firstComma));
    auto g = to_uint32(sv.substr(firstComma + 1, secondComma - firstComma - 1));
    auto b = to_uint32(sv.substr(secondComma + 1));

    if (r && g && b && *r <= 100 && *g <= 100 && *b <= 100) {
        out.r = static_cast<uint8_t>(*r);
        out.g = static_cast<uint8_t>(*g);
        out.b = static_cast<uint8_t>(*b);
    }
}

void parsePinLine(const std::string& line, LedConfig& out)
{
    std::string_view sv(line);
    auto pipePos = sv.find('|');
    auto mainPart = sv.substr(0, pipePos);

    auto splitPoint = mainPart.find(',');
    auto lengthStr = mainPart.substr(0, splitPoint);
    if (auto parsed = to_uint32(lengthStr)) {
        out.length = *parsed;
    }
    if (splitPoint != std::string_view::npos) {
        out.colorConfig = parseColorConfig(std::string(mainPart.substr(splitPoint + 1)), LedColorConfig::RGB);
    }
    if (pipePos != std::string_view::npos) {
        parseColorModifiers(sv.substr(pipePos + 1), out.modifiers);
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

ColorModifiers LedsConfiguration::getColorModifiers(uint32_t pin) const
{
    return leds[pin].modifiers;
}

void LedsConfiguration::setColorModifiers(uint32_t pin, ColorModifiers modifiers)
{
    leds[pin].modifiers = modifiers;
    storeConfig();

    app.display->setColorModifiers(pin, modifiers);
}

void LedsConfiguration::storeConfig()
{
    std::array<char, 64> buf{};
    ess::stringstream ss{ess::buffer_writer{buf}};
    for (uint32_t i = 0; i < getNumberOfPins(); ++i) {
        if (i > 0) {
            ss << '\n';
        }
        const auto& led = leds[i];
        ss << led.length << ',' << to_char(led.colorConfig)
           << '|' << static_cast<unsigned>(led.modifiers.r)
           << ',' << static_cast<unsigned>(led.modifiers.g)
           << ',' << static_cast<unsigned>(led.modifiers.b);
    }
    if (!ss.good()) {
        printf("[LedsConfiguration]storeConfig buffer too small\n");
        return;
    }
    app.storage->store("cfg/leds", ss.str());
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

ColorOrder to_colorOrder(LedColorConfig val)
{
    for(const auto& entry : kColorConfigMappings) {
        if(entry.config == val) {
            return entry.order;
        }
    }
    return ColorOrder::GRB;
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
