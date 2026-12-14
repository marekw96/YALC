
#include "BrightnessApi.hpp"
#include "converts.hpp"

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