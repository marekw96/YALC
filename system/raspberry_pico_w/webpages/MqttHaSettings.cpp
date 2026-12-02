#include "MqttHaSettings.hpp"

#include "MqttManager.hpp"

#include "static/header.html.hpp"
#include "static/footer.html.hpp"

#include "WebHelpers.hpp"

MqttHaSettingsPage::MqttHaSettingsPage(Application &app)
    :app(app)
{}

Response MqttHaSettingsPage::handle(const Request &request)
{
    Response response;

    response.headers.push_back(Headers::ContentType::text_html);
    response.write(header_html);
    printStatus(response);
    response.write("<br />");
    printForm(response);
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

    response.write("<form method=\"POST\">");
    response.write(web::label_switch("Enabled", "enabled", mqttConfig.enabled)).write("<br />");
    response.write(web::label_text_input("Server IP", "server_ip", mqttConfig.server)).write("<br />");
    response.write(web::label_text_input("Server port", "server_port", std::to_string(mqttConfig.port))).write("<br />");
    response.write(web::label_text_input("User name", "username", mqttConfig.user)).write("<br />");
    response.write(web::label_text_input("User password", "password", mqttConfig.password)).write("<br />");
    response.write(web::label_text_input("Unique device name", "device_name", mqttConfig.device_name)).write("<br />");
    response.write(web::button("Update"));
    response.write("</form>");
}