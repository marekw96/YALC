#pragma once

#include "WebServer.hpp"
#include "Application.hpp"

class BrightnessApi {
public:
    BrightnessApi(Application& app);
    Response handle(const Request& request);
    RequestHandler getHandler();
private:
    Application& app;
};