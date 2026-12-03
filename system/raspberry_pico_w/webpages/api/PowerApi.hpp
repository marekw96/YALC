#pragma once

#include "WebServer.hpp"
#include "Application.hpp"

class PowerApi {
public:
    PowerApi(Application& app);
    Response handle(const Request& request);
    RequestHandler getHandler();
private:
    Application& app;
};