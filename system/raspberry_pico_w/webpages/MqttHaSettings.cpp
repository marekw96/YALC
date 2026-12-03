#include "MqttHaSettings.hpp"

#include "MqttManager.hpp"

#include "static/header.html.hpp"
#include "static/footer.html.hpp"

#include "WebHelpers.hpp"
#include <string_view>
#include <optional>
#include <charconv>

namespace {
static bool isValidIpAddress(std::string_view ip)
{
    int dots = 0;
    size_t i = 0;
    const size_t n = ip.size();

    while (i < n) {
        if (dots > 3) return false;
        if (ip[i] < '0' || ip[i] > '9') return false;

        // drop leading zeros, ex. "01" (just "0" is OK)
        if (ip[i] == '0' && i + 1 < n && ip[i + 1] != '.') return false;

        int val = 0;
        int digits = 0;
        while (i < n && ip[i] >= '0' && ip[i] <= '9') {
            val = val * 10 + (ip[i] - '0');
            if (++digits > 3 || val > 255) return false;
            ++i;
        }

        if (i < n) {
            if (ip[i] != '.') return false;
            ++dots;
            ++i;
            if (i == n) return false; // end with dot ex. "1.2.3."
        }
    }

    return dots == 3;
}

std::optional<uint16_t> to_uint16(std::string_view sv) {
    uint16_t value = 0;
    auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), value);

    if (ec == std::errc{} && ptr == sv.data() + sv.size()) {
        return value;
    }
    return std::nullopt;
}
bool isNameValid(std::string_view name) {
    if (name.empty()) return false;

    for (char c : name) {
        const bool isLetter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool isDigit  = (c >= '0' && c <= '9');
        const bool isSymbol = (c == '_' || c == '-');

        if (!isLetter && !isDigit && !isSymbol) {
            return false;
        }
    }
    return true;
}
}

MqttHaSettingsPage::MqttHaSettingsPage(Application &app)
    :app(app)
{}

Response MqttHaSettingsPage::handle(const Request &request)
{
    Response response;

    response.headers.push_back(Headers::ContentType::text_html);
    web::printHeader(response, app);

    if(request.uri.find("/mqttHaSettings/sendHaDiscovery") == 0){
        handleSendHaDiscovery(request, response);
    }
    else if(request.uri.find("/mqttHaSettings/updateSettings") == 0){
        handleSettingsUpdate(request, response);
    }

    printStatus(response);
    response.write("<br />");

    printForm(response);
    response.write("<br />");

    response.write(web::url("Send HA discovery", "/mqttHaSettings/sendHaDiscovery"));

    response.write(footer_html);
    return response;
}

RequestHandler MqttHaSettingsPage::getHandler()
{
    RequestHandler req;
    req.uri = "/mqttHaSettings/*";
    req.handlerObject = this;
    req.handler = reinterpret_cast<RequestHandlerFunc>(&MqttHaSettingsPage::handle);

    return req;
}

void MqttHaSettingsPage::printStatus(Response& response)
{
    response.write("Mqtt status: ").write(to_str(app.mqttManager->getStatus())).write("<br />");
}

void MqttHaSettingsPage::printForm(Response& response)
{
    const auto& mqttConfig = app.mqttManager->getConfig();

    response.write("<form method=\"POST\" action=\"/mqttHaSettings/updateSettings\">");
    response.write(web::label_switch("Enabled", "enabled", mqttConfig.enabled)).write("<br />");
    response.write(web::label_text_input("Server IP", "server_ip", mqttConfig.server)).write("<br />");
    response.write(web::label_text_input("Server port", "server_port", std::to_string(mqttConfig.port))).write("<br />");
    response.write(web::label_text_input("User name", "username", mqttConfig.user)).write("<br />");
    response.write(web::label_text_input("User password", "password", mqttConfig.password)).write("<br />");
    response.write(web::label_text_input("Unique device name", "device_name", mqttConfig.device_name)).write("<br />");
    response.write(web::button("Update"));
    response.write("</form>");
}

void MqttHaSettingsPage::handleSendHaDiscovery(const Request &request, Response &response)
{
    auto status = app.mqttManager->sendHomeAssistantDiscovery();

    switch(status)
    {
        case HaSendDiscoveryStatus::OK:
            response.write("Send HomeAssistant discovery message</strong><br /><br />");
            break;
        case HaSendDiscoveryStatus::FAILED_WHILE_SENDING:
            response.write("<strong>Failed while sending message</strong><br /><br />");
            break;
        case HaSendDiscoveryStatus::NOT_CONNECTED_TO_MQTT:
            response.write("<strong>Unable to send discovery message because mqtt server is not connected<br /><br /></strong>");
            break;
    }
}

void MqttHaSettingsPage::handleSettingsUpdate(const Request &request, Response &response)
{
    auto enabledParam = request.getParameter("enabled");
    auto serverIpParam = request.getParameter("server_ip");
    auto serverPortParam = request.getParameter("server_port");
    auto usernameParam = request.getParameter("username");
    auto passwordParam = request.getParameter("password");
    auto deviceNameParam = request.getParameter("device_name");
    auto castedServerPort = to_uint16(serverPortParam->value);

    if(!serverIpParam || !isValidIpAddress(serverIpParam->value))
    {
        response.write("<strong>Invalid IP address. Should be in format 123.321.123.123</strong><br /><br />");
        return;
    }

    if(!serverPortParam || !castedServerPort)
    {
        response.write("<strong>Invalid server port</strong><br /><br />");
        return;
    }

    if(!usernameParam)
    {
        response.write("<strong>Invalid username</strong><br /><br />");
        return;
    }

    if(!passwordParam)
    {
        response.write("<strong>Invalid password parameter</strong><br /><br />");
        return;
    }

    if(!deviceNameParam || !isNameValid(deviceNameParam->value))
    {
        response.write("<strong>Device name not allowed. Allowed only a-z, A-Z, 0-9, _ and - characters</strong><br /><br />");
        return;
    }

    MqttConfig newConfig;
    newConfig.enabled = (bool)enabledParam;
    newConfig.server = serverIpParam->value;
    newConfig.port = *castedServerPort;
    newConfig.user = usernameParam->value;
    newConfig.password = passwordParam->value;
    newConfig.device_name = deviceNameParam->value;

    app.mqttManager->updateConfig(newConfig);
    response.write("<strong>Updated config</strong><br /><br />");
}
