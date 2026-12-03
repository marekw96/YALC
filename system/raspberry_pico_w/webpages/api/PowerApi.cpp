
#include "PowerApi.hpp"

PowerApi::PowerApi(Application &app)
    :app(app)
{
}

Response PowerApi::handle(const Request &request)
{
    Response response;
    response.headers.push_back(Headers::ContentType::text_html);

    if(request.uri == "/api/power/on")
    {
        app.enableAnimation(app);
        response.write("ON");
    }
    else if(request.uri == "/api/power/off")
    {
        app.disableAnimation(app);
        response.write("OFF");
    }
    else {
        response.write("Failed");
    }

    return response;
}

RequestHandler PowerApi::getHandler()
{
    RequestHandler req;
    req.uri = "/api/power/*";
    req.handlerObject = this;
    req.handler = reinterpret_cast<RequestHandlerFunc>(&PowerApi::handle);

    return req;
}