#include "RebootPage.hpp"

#include "static/header.html.hpp"
#include "static/footer.html.hpp"

#include "hardware/watchdog.h"
#include "WebHelpers.hpp"
#include "pico/bootrom.h"

RebootPage::RebootPage(Application &app)
    :app(app)
{
}

Response RebootPage::handle(const Request &request)
{
    Response response;
    response.headers.push_back(Headers::ContentType::text_html);
    web::printHeader(response, app);

    if(request.uri.find("/reboot/normal/yes") == 0)
    {
        handleRebootAgreement(request, response);
    }
    else if(request.uri.find("/reboot/flash/yes") == 0)
    {
        handleRebootToFlashAgreement(request, response);
    }
    else
    {
        response.write("Click <a href=\"reboot/normal/yes\">HERE</a> to reboot device<br />");
        response.write("<br />");
        response.write("Click <a href=\"reboot/flash/yes\">HERE</a> to reboot into flash mode<br />");
    }

    response.write(footer_html);
    return response;
}

RequestHandler RebootPage::getHandler()
{
    RequestHandler req;
    req.uri = "/reboot/*";
    req.handlerObject = this;
    req.handler = reinterpret_cast<RequestHandlerFunc>(&RebootPage::handle);

    return req;
}

void RebootPage::handleRebootAgreement(const Request &request, Response &response)
{
    response.write("<strong>Device will be rebooted</strong><br />");
    app.shouldBeRebooted = true;
    watchdog_reboot(0, SRAM_END, 350);
}

void RebootPage::handleRebootToFlashAgreement(const Request &request, Response &response)
{
    response.write("<strong>Device will be to flash mode</strong><br />");
    app.shouldBeRebooted = true;
    reset_usb_boot(0, 0);
}
