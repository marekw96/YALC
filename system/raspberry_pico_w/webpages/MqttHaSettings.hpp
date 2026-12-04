#pragma once

#include "WebServer.hpp"
#include "Application.hpp"

class MqttHaSettingsPage {
public:
    MqttHaSettingsPage(Application& app);
    Response handle(const Request& request);
    RequestHandler getHandler();
private:
    Application& app;

    void printStatus(Response& response);
    void printForm(Response& response);
    void handleSendHaDiscovery(const Request &request, Response &response);
    void handleSettingsUpdate(const Request &request, Response &response);
};