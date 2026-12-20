#include "LedsConfigurationPage.hpp"

#include "static/header.html.hpp"
#include "static/footer.html.hpp"

#include "LedsConfiguration.hpp"
#include "WebHelpers.hpp"
#include "converts.hpp"

LedsConfigurationPage::LedsConfigurationPage(Application &app)
    :app(app)
{
}

Response LedsConfigurationPage::handle(const Request &request)
{
    Response response;

    auto printPin = [&](uint32_t id) {
        const auto current = app.ledsConfiguration->getColorConfig(id);
        response.write("PIN ").write(std::to_string(id))
                .write(" <input type=\"number\" name=\"pin").write(std::to_string(id)).write("\" value=\"").write(std::to_string(app.ledsConfiguration->getPixelsFor(id))).write("\" />")
                .write("<select name=\"colorConfig").write(std::to_string(id)).write("\">");
        for (const auto cc : ALL_LED_COLOR_CONFIGS) {
            const char* name = to_char(cc);
            response.write("<option value=\"").write(name).write("\"")
                    .write(current == cc ? " selected" : "")
                    .write(">").write(name).write("</option>");
        }
        response.write("</select>")
                .write("<br />");
    };

    auto printColorModifiers = [&](uint32_t id) {
        auto modifiers = app.ledsConfiguration->getColorModifiers(id);

        response.write("R:<input type=\"number\" name=\"color_r_").write(std::to_string(id)).write("\" min=\"0\" max=\"100\" value=\"").write(std::to_string(modifiers.r)).write("\" />");
        response.write("G:<input type=\"number\" name=\"color_g_").write(std::to_string(id)).write("\" min=\"0\" max=\"100\" value=\"").write(std::to_string(modifiers.g)).write("\" />");
        response.write("B:<input type=\"number\" name=\"color_b_").write(std::to_string(id)).write("\" min=\"0\" max=\"100\" value=\"").write(std::to_string(modifiers.b)).write("\" />");
        response.write("<br />");
    };

    response.headers.push_back(Headers::ContentType::text_html);
    web::printHeader(response, app);

    if(request.uri.find("/leds/change") == 0){
        handleChaningPixelsNumber(request, response);
    }

    response.write("Number of pins avaliable: ").write(std::to_string(app.ledsConfiguration->getNumberOfPins())).write("<br />");
    response.write("LED type: ws2812b<br />");
    response.write("<form method=\"POST\" action=\"/leds/change\">");
    printPin(0);
    printColorModifiers(0);

    response.write("<br />");

    printPin(1);
    printColorModifiers(1);
    response.write("<button>Change</button>");

    response.write(footer_html);
    return response;
}

RequestHandler LedsConfigurationPage::getHandler()
{
    RequestHandler req;
    req.uri = "/leds/*";
    req.handlerObject = this;
    req.handler = reinterpret_cast<RequestHandlerFunc>(&LedsConfigurationPage::handle);

    return req;
}

void LedsConfigurationPage::handleChaningPixelsNumber(const Request &request, Response &response)
{
    auto pin0 = request.getParameter("pin0");
    auto pin1 = request.getParameter("pin1");

    auto cc0 = request.getParameter("colorConfig0");
    auto cc1 = request.getParameter("colorConfig1");

    auto r0 = request.getParameter("color_r_0");
    auto g0 = request.getParameter("color_g_0");
    auto b0 = request.getParameter("color_b_0");
    auto r1 = request.getParameter("color_r_1");
    auto g1 = request.getParameter("color_g_1");
    auto b1 = request.getParameter("color_b_1");

    if(!pin0.isOk() || !pin1.isOk() || !cc0.isOk() || !cc1.isOk()
       || !r0.isOk() || !g0.isOk() || !b0.isOk()
       || !r1.isOk() || !g1.isOk() || !b1.isOk()) {
        response.write("Please provide values<br />");
        return;
    }

    auto parseModifier = [](std::string_view rStr, std::string_view gStr, std::string_view bStr) -> std::optional<ColorModifiers> {
        auto r = to_uint16(rStr);
        auto g = to_uint16(gStr);
        auto b = to_uint16(bStr);
        if(!r || !g || !b || *r > 100 || *g > 100 || *b > 100) {
            return std::nullopt;
        }
        return ColorModifiers{static_cast<uint8_t>(*r), static_cast<uint8_t>(*g), static_cast<uint8_t>(*b)};
    };

    auto pin0value = to_uint32(pin0->value);
    auto pin1value = to_uint32(pin1->value);
    auto mod0 = parseModifier(r0->value, g0->value, b0->value);
    auto mod1 = parseModifier(r1->value, g1->value, b1->value);
    if(!pin0value || !pin1value || !mod0 || !mod1) {
        response.write("Please provide valid values<br />");
        return;
    }

    app.ledsConfiguration->setPixelsFor(0, *pin0value);
    app.ledsConfiguration->setPixelsFor(1, *pin1value);

    app.ledsConfiguration->setColorConfigFor(0, parseColorConfig(cc0->value, LedColorConfig::GRB));
    app.ledsConfiguration->setColorConfigFor(1, parseColorConfig(cc1->value, LedColorConfig::GRB));

    app.ledsConfiguration->setColorModifiers(0, *mod0);
    app.ledsConfiguration->setColorModifiers(1, *mod1);

    response.write("Update leds lenghts<br />");
    response.write("<strong>Changes will be applied after reboot</strong><br />");
}
