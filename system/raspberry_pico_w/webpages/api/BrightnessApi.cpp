
#include "BrightnessApi.hpp"

#include <charconv>
#include <optional>
#include <string_view>

namespace {
std::optional<uint16_t> to_uint16(std::string_view sv) {
    uint16_t value = 0;
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);

    if (ec == std::errc{} && ptr == sv.data() + sv.size()) {
        return value;
    }
    return std::nullopt;
}
}

BrightnessApi::BrightnessApi(Application &app)
    :app(app)
{
}

Response BrightnessApi::handle(const Request &request)
{
    Response response;
    response.headers.push_back(Headers::ContentType::text_html);

    auto valueParam = request.getParameter("value");
    if(!valueParam)
    {
        return response.write("No parameter");
    }

    auto value = to_uint16(valueParam->value);
    if(!value){
        return response.write("Unable to cast");
    }

    auto newBrightness = *value;
    if(newBrightness > 100){
        return response.write("Value too big");
    }

    app.display->setBrightness(newBrightness);

    return response.write(valueParam->value);
}

RequestHandler BrightnessApi::getHandler()
{
    RequestHandler req;
    req.uri = "/api/brightness/*";
    req.handlerObject = this;
    req.handler = reinterpret_cast<RequestHandlerFunc>(&BrightnessApi::handle);

    return req;
}